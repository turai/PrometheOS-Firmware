#include "ftpServer.h"
#include "socketUtility.h"
#include "fileSystem.h"
#include "driveManager.h"
#include "crc32.h"
#include "stringUtility.h"
#include "utils.h"
#include "xdonServer.h"
#include "xboxinternals.h"

#include <xtl.h>
#include <stdlib.h>
#include <stdarg.h>
#include <ctype.h>

/*
 * FTP server.
 *
 * Files on the hard disk and memory units are read and written with the NT
 * file API on handles opened for asynchronous I/O. A transfer keeps two
 * buffers: while the disk reads or writes one of them, the network fills or
 * drains the other. When the transfer starts at an aligned offset the handle
 * bypasses the file cache (FILE_NO_INTERMEDIATE_BUFFERING); the last block of
 * an upload is then padded to the alignment and the file is cut back to its
 * real length afterwards.
 *
 * The SD card is not a file system the kernel knows; it is still reached
 * through the fileSystem class, under a lock, because fileSystem keeps its
 * handles in a table that is not thread safe.
 */

#define SERVERID "PrometheOS FTP, welcome..."

// Set to 0 to go through the file cache for every transfer.
#define FTP_UNBUFFERED 1

// Downloads: disk read size, two buffers.
#define FTP_CHUNK_SIZE (1024 * 1024)
// Send buffer for download sockets.
#define FTP_DOWNLOAD_SNDBUF (128 * 1024)
#define FTP_ALIGNMENT 4096
#define FTP_SEND_SLICE (64 * 1024)
// Uploads: buffer size and count as UnleashX uses them (1 MB, two buffers).
#define FTP_RECV_CHUNK_SIZE (1024 * 1024)
#define FTP_RECV_BUFFERS 2
// Uploads extend the file this far ahead of the data, so the file system
// allocates clusters in large steps instead of on every write.
#define FTP_PREALLOC_STEP ((uint64_t)16 * 1024 * 1024)
// Receive window for upload sockets; backed by the XNet private pool.
#define FTP_UPLOAD_RCVBUF (128 * 1024)
#define FTP_THREAD_STACK_SIZE (64 * 1024)
#define FTP_COMMAND_TIMEOUT_MS (300 * 1000)
#define FTP_DATA_TIMEOUT_S 60
#define FTP_POLL_MS 250
#define FTP_INPUT_SIZE 2048
#define FTP_LINE_SIZE 1024
#define FTP_PASV_PORT_FIRST 6000
#define FTP_PASV_PORT_COUNT 1000

#define FTP_STATUS_PENDING ((NTSTATUS)0x00000103L)
#define FTP_STATUS_END_OF_FILE ((NTSTATUS)0xC0000011L)

// NtCreateFile CreateDisposition
#define FTP_FILE_OPEN 0x00000001
#define FTP_FILE_OPEN_IF 0x00000003
#define FTP_FILE_OVERWRITE_IF 0x00000005

// NtCreateFile CreateOptions
#define FTP_FILE_DIRECTORY_FILE 0x00000001
#define FTP_FILE_SEQUENTIAL_ONLY 0x00000004
#define FTP_FILE_NO_INTERMEDIATE_BUFFERING 0x00000008
#define FTP_FILE_SYNCHRONOUS_IO_NONALERT 0x00000020
#define FTP_FILE_NON_DIRECTORY_FILE 0x00000040

#define FTP_OBJ_CASE_INSENSITIVE 0x00000040

// FILE_INFORMATION_CLASS
#define FTP_FileBasicInformation 4
#define FTP_FileEndOfFileInformation 20

typedef struct FTP_FILE_BASIC_INFORMATION {
    LARGE_INTEGER CreationTime;
    LARGE_INTEGER LastAccessTime;
    LARGE_INTEGER LastWriteTime;
    LARGE_INTEGER ChangeTime;
    ULONG FileAttributes;
} FTP_FILE_BASIC_INFORMATION;

typedef struct FTP_FILE_NETWORK_OPEN_INFORMATION {
    LARGE_INTEGER CreationTime;
    LARGE_INTEGER LastAccessTime;
    LARGE_INTEGER LastWriteTime;
    LARGE_INTEGER ChangeTime;
    LARGE_INTEGER AllocationSize;
    LARGE_INTEGER EndOfFile;
    ULONG FileAttributes;
    ULONG Reserved;
} FTP_FILE_NETWORK_OPEN_INFORMATION;

typedef struct FTP_FILE_END_OF_FILE_INFORMATION {
    LARGE_INTEGER EndOfFile;
} FTP_FILE_END_OF_FILE_INFORMATION;

#ifdef RXDK
inline NTSTATUS NtSetInformationFile(HANDLE file, IO_STATUS_BLOCK* status, PVOID information, ULONG length, ULONG informationClass) {
    return NtSetInformationFile(file, status, information, length, (FILE_INFORMATION_CLASS)informationClass);
}
inline NTSTATUS NtQueryFullAttributesFile(OBJECT_ATTRIBUTES* attributes, PVOID information) {
    return NtQueryFullAttributesFile(attributes, (PFILE_NETWORK_OPEN_INFORMATION)information);
}
#else
extern "C" {
NTSTATUS WINAPI NtCreateFile(HANDLE* FileHandle, ACCESS_MASK DesiredAccess, OBJECT_ATTRIBUTES* ObjectAttributes,
    IO_STATUS_BLOCK* IoStatusBlock, LARGE_INTEGER* AllocationSize, ULONG FileAttributes, ULONG ShareAccess,
    ULONG CreateDisposition, ULONG CreateOptions);
NTSTATUS WINAPI NtSetInformationFile(
    HANDLE FileHandle, IO_STATUS_BLOCK* IoStatusBlock, PVOID FileInformation, ULONG Length, ULONG FileInformationClass);
NTSTATUS WINAPI NtQueryFullAttributesFile(OBJECT_ATTRIBUTES* ObjectAttributes, PVOID FileInformation);
NTSTATUS WINAPI NtFlushBuffersFile(HANDLE FileHandle, IO_STATUS_BLOCK* IoStatusBlock);
}
#endif

namespace {

const DWORD FTP_BUFFER_ATTRS = MAKE_XALLOC_ATTRIBUTES(0, FALSE, FALSE, FALSE, eXALLOCAllocatorId_GameMin,
    XALLOC_PHYSICAL_ALIGNMENT_4K, XALLOC_MEMPROTECT_READWRITE, FALSE, XALLOC_MEMTYPE_PHYSICAL);

LONG activeConnections = 0;
LONG pasvPortCounter = 0;
int mMaxConnections;
volatile bool mStopRequested;
SOCKET sListen = INVALID_SOCKET;
HANDLE mListenThreadHandle = NULL;
CRITICAL_SECTION mSdLock;
bool mSdLockReady = false;

const char* const kMonths[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

// ---------------------------------------------------------------------------
// Connection state

struct Conn {
    SOCKET cmd;
    sockaddr_in cmdLocal;
    sockaddr_in cmdPeer;

    char in[FTP_INPUT_SIZE];
    int inLen;

    bool loggedIn;
    char* user;
    char* cwd;
    char* rnfrVirtual;
    uint64_t restOffset;

    SOCKET pasv;
    bool havePort;
    sockaddr_in portAddr;
};

enum LineResult { LINE_NONE = 0, LINE_OK = 1, LINE_TOO_LONG = 2, LINE_CLOSED = -1 };

enum PathKind { PathRoot, PathNative, PathSd, PathInvalid };

struct FtpStat {
    bool exists;
    bool isDir;
    uint64_t size;
    FILETIME mtime; // UTC
};

struct FtpEntry {
    char name[256];
    bool isDir;
    uint64_t size;
    FILETIME mtime; // UTC
};

struct EntryList {
    FtpEntry* items;
    int count;
    int capacity;
};

struct StrBuf {
    char* data;
    int len;
    int capacity;
};

// ---------------------------------------------------------------------------
// Small helpers

void freeStr(char*& s) {
    free(s);
    s = NULL;
}

void setStr(char*& s, const char* value) {
    free(s);
    s = value ? strdup(value) : NULL;
}

bool sendAll(SOCKET s, const char* data, int len) {
    while (len > 0) {
        int sent = send(s, data, len, 0);
        if (sent == SOCKET_ERROR || sent <= 0) {
            return false;
        }
        data += sent;
        len -= sent;
    }
    return true;
}

bool reply(Conn* c, const char* format, ...) {
    char buffer[1024];
    va_list args;
    va_start(args, format);
    int len = _vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (len < 0 || len >= (int)sizeof(buffer)) {
        len = sizeof(buffer) - 3;
        buffer[len++] = '\r';
        buffer[len++] = '\n';
        buffer[len] = 0;
    }
    return sendAll(c->cmd, buffer, len);
}

void sbInit(StrBuf* sb) {
    sb->data = NULL;
    sb->len = 0;
    sb->capacity = 0;
}

bool sbAppend(StrBuf* sb, const char* format, ...) {
    char buffer[1024];
    va_list args;
    va_start(args, format);
    int len = _vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (len < 0 || len >= (int)sizeof(buffer)) {
        len = sizeof(buffer) - 1;
    }
    if (sb->len + len + 1 > sb->capacity) {
        int capacity = sb->capacity ? sb->capacity * 2 : 4096;
        while (capacity < sb->len + len + 1) {
            capacity *= 2;
        }
        char* data = (char*)realloc(sb->data, capacity);
        if (data == NULL) {
            return false;
        }
        sb->data = data;
        sb->capacity = capacity;
    }
    memcpy(sb->data + sb->len, buffer, len);
    sb->len += len;
    sb->data[sb->len] = 0;
    return true;
}

void sbFree(StrBuf* sb) {
    free(sb->data);
    sbInit(sb);
}

// Writes path between double quotes, doubling any quote inside (RFC 959).
void quotePath(char* out, int outSize, const char* path) {
    int o = 0;
    out[o++] = '"';
    for (const char* p = path; *p && o < outSize - 3; p++) {
        if (*p == '"') {
            out[o++] = '"';
        }
        out[o++] = *p;
    }
    out[o++] = '"';
    out[o] = 0;
}

bool parseUInt64(const char* s, uint64_t& value) {
    if (s == NULL || *s < '0' || *s > '9') {
        return false;
    }
    uint64_t result = 0;
    while (*s >= '0' && *s <= '9') {
        result = result * 10 + (uint64_t)(*s - '0');
        s++;
    }
    if (*s != 0) {
        return false;
    }
    value = result;
    return true;
}

uint64_t largeToU64(const LARGE_INTEGER& value) {
    return (uint64_t)value.QuadPart;
}

void setSocketBuffers(SOCKET s) {
    uint32_t size = 0;
    socketUtility::setSocketRecvSize(s, size);
    socketUtility::setSocketSendSize(s, size);
}

void setNoDelay(SOCKET s) {
#ifdef TCP_NODELAY
    BOOL noDelay = TRUE;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char*)&noDelay, sizeof(noDelay));
#endif
}

void closeSock(SOCKET& s) {
    if (s != INVALID_SOCKET) {
        closesocket(s);
        s = INVALID_SOCKET;
    }
}

// Waits until s can be read (or an error / close is pending). Returns 1 when
// readable, 0 on timeout, -1 on error.
int waitReadable(SOCKET s, int timeoutMs) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(s, &fds);
    timeval tv;
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
    int result = select(0, &fds, NULL, NULL, &tv);
    if (result == SOCKET_ERROR) {
        return -1;
    }
    return result > 0 ? 1 : 0;
}

// ---------------------------------------------------------------------------
// Virtual paths

char* cleanVirtualPath(const char* virtualPath) {
    const char* in = virtualPath;
    char* buf = new char[strlen(in) + 4];
    buf[0] = '\0';
    buf[1] = '\0';
    buf[2] = '\0';
    char* out = buf + 3;
    do {
        *out = *in;
        if (*out == '\\')
            *out = '/'; // convert backslashes to forward slashes
        if ((*out == '\0') || (*out == '/')) {
            if (out[-1] == '.') { // output ends with "."
                if (out[-2] == '\0')
                    --out; // entire output is "."
                else if (out[-2] == '/') { // output ends with "/."
                    if (out[-3] == '\0')
                        --out; // entire output is "/."
                    else
                        out -= 2;
                } else if (out[-2] == '.') { // output ends with ".."
                    if (out[-3] == '\0')
                        out -= 2; // entire output is ".."
                    else if (out[-3] == '/') { // output ends with "/.."
                        if (out[-4] == '\0')
                            out -= 2; // entire output is "/.."
                        else {
                            out -= 3;
                            while ((out[-1] != '\0') && (out[-1] != '/'))
                                --out;
                        }
                    }
                } else
                    ++in;
            } else {
                ++in;
                if (out[-1] != '/')
                    ++out;
            }
        } else
            ++in, ++out;
    } while (in[-1] != '\0');

    char* result = strdup(buf + 3);
    delete[] buf;

    // No trailing slash, except for the root itself.
    size_t len = strlen(result);
    while (len > 1 && result[len - 1] == '/') {
        result[--len] = 0;
    }
    if (len == 0) {
        free(result);
        result = strdup("/");
    }
    return result;
}

char* resolveRelative(const char* currentVirtual, const char* relativeVirtual) {
    if (relativeVirtual[0] != '/' && relativeVirtual[0] != '\\') {
        char* newVirtual = stringUtility::formatString("%s/%s", currentVirtual, relativeVirtual);
        char* result = cleanVirtualPath(newVirtual);
        free(newVirtual);
        return result;
    }
    return cleanVirtualPath(relativeVirtual);
}

// Maps a cleaned virtual path to the console path behind it ("HDD0-E:\dir").
// *native is set for PathNative and PathSd and must be freed.
PathKind mapPath(const char* virtualPath, char** native) {
    *native = NULL;
    if (strcmp(virtualPath, "/") == 0) {
        return PathRoot;
    }
    if (driveManager::ftpPathMounted(virtualPath) == false) {
        return PathInvalid;
    }
    char* mapped = driveManager::mapFtpPath(virtualPath);
    if (mapped == NULL) {
        return PathInvalid;
    }
    if (_strnicmp(mapped, "SDCARD:", 7) == 0) {
        *native = mapped;
        return PathSd;
    }
    char* colon = strchr(mapped, ':');
    if (colon == NULL || mapped[0] == '/' || mapped[0] == '\\') {
        free(mapped);
        return PathInvalid;
    }
    // "HDD0-E:" -> "HDD0-E:\"; "HDD0-E:\dir\" -> "HDD0-E:\dir"
    size_t len = strlen(mapped);
    if (colon[1] == 0) {
        char* rooted = (char*)malloc(len + 2);
        strcpy(rooted, mapped);
        strcat(rooted, "\\");
        free(mapped);
        mapped = rooted;
    } else {
        while (len > (size_t)(colon - mapped) + 2 && mapped[len - 1] == '\\') {
            mapped[--len] = 0;
        }
    }
    *native = mapped;
    return PathNative;
}

bool isDriveRoot(const char* native) {
    size_t len = strlen(native);
    return len >= 2 && native[len - 1] == '\\' && native[len - 2] == ':';
}

char* joinNative(const char* dir, const char* name) {
    size_t len = strlen(dir);
    bool needSep = len > 0 && dir[len - 1] != '\\';
    char* result = (char*)malloc(len + strlen(name) + 2);
    strcpy(result, dir);
    if (needSep) {
        strcat(result, "\\");
    }
    strcat(result, name);
    return result;
}

// ---------------------------------------------------------------------------
// NT file helpers

struct ObjectPath {
    char buffer[MAX_PATH + 8];
    STRING str;
    OBJECT_ATTRIBUTES attrs;
};

bool initObjectPath(ObjectPath* op, const char* native) {
    if (strlen(native) + 5 > sizeof(op->buffer)) {
        return false;
    }
    strcpy(op->buffer, "\\??\\");
    strcat(op->buffer, native);
    RtlInitAnsiString(&op->str, op->buffer);
    op->attrs.RootDirectory = NULL;
    op->attrs.ObjectName = &op->str;
    op->attrs.Attributes = FTP_OBJ_CASE_INSENSITIVE;
    return true;
}

NTSTATUS ntOpen(const char* native, ACCESS_MASK access, ULONG share, ULONG disposition, ULONG options, HANDLE* handle) {
    ObjectPath op;
    if (!initObjectPath(&op, native)) {
        return STATUS_UNSUCCESSFUL;
    }
    IO_STATUS_BLOCK iosb;
    *handle = INVALID_HANDLE_VALUE;
    NTSTATUS status = NtCreateFile(
        handle, access | SYNCHRONIZE, &op.attrs, &iosb, NULL, FILE_ATTRIBUTE_NORMAL, share, disposition, options);
    if (status < 0) {
        *handle = INVALID_HANDLE_VALUE;
    }
    return status;
}

NTSTATUS ntSetEndOfFile(HANDLE handle, uint64_t size) {
    FTP_FILE_END_OF_FILE_INFORMATION info;
    info.EndOfFile.QuadPart = (LONGLONG)size;
    IO_STATUS_BLOCK iosb;
    return NtSetInformationFile(handle, &iosb, &info, sizeof(info), FTP_FileEndOfFileInformation);
}

void fillDefaultTime(FILETIME* ft) {
    SYSTEMTIME st;
    memset(&st, 0, sizeof(st));
    st.wYear = 2000;
    st.wMonth = 1;
    st.wDay = 1;
    SystemTimeToFileTime(&st, ft);
}

void fileTimeFromFatx(const fileSystem::FileTime& in, FILETIME* out) {
    SYSTEMTIME st;
    memset(&st, 0, sizeof(st));
    st.wYear = in.year;
    st.wMonth = in.month;
    st.wDay = in.day;
    st.wHour = in.hour;
    st.wMinute = in.minute;
    st.wSecond = in.second;
    if (SystemTimeToFileTime(&st, out) == FALSE) {
        fillDefaultTime(out);
    }
}

bool statPath(PathKind kind, const char* native, FtpStat* st) {
    memset(st, 0, sizeof(*st));
    fillDefaultTime(&st->mtime);
    if (kind == PathRoot) {
        st->exists = true;
        st->isDir = true;
        return true;
    }
    if (kind == PathSd) {
        // "SDCARD:" and "SDCARD:\" are the card's root.
        if (native[7] == 0 || (native[7] == '\\' && native[8] == 0)) {
            st->exists = true;
            st->isDir = true;
            return true;
        }
        EnterCriticalSection(&mSdLock);
        fileSystem::FileInfoDetail* detail = fileSystem::fileGetFileInfoDetail(native);
        LeaveCriticalSection(&mSdLock);
        if (detail == NULL) {
            return false;
        }
        st->exists = true;
        st->isDir = detail->isDirectory;
        st->size = detail->size;
        fileTimeFromFatx(detail->writeTime, &st->mtime);
        delete detail;
        return true;
    }
    if (kind != PathNative) {
        return false;
    }
    if (isDriveRoot(native)) {
        st->exists = true;
        st->isDir = true;
        return true;
    }
    ObjectPath op;
    if (!initObjectPath(&op, native)) {
        return false;
    }
    FTP_FILE_NETWORK_OPEN_INFORMATION info;
    memset(&info, 0, sizeof(info));
    if (NtQueryFullAttributesFile(&op.attrs, &info) < 0) {
        return false;
    }
    st->exists = true;
    st->isDir = (info.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    st->size = st->isDir ? 0 : largeToU64(info.EndOfFile);
    st->mtime.dwLowDateTime = info.LastWriteTime.LowPart;
    st->mtime.dwHighDateTime = (DWORD)info.LastWriteTime.HighPart;
    return true;
}

// ---------------------------------------------------------------------------
// Directory listings

void entriesInit(EntryList* list) {
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

void entriesFree(EntryList* list) {
    free(list->items);
    entriesInit(list);
}

FtpEntry* entriesAdd(EntryList* list) {
    if (list->count == list->capacity) {
        int capacity = list->capacity ? list->capacity * 2 : 64;
        FtpEntry* items = (FtpEntry*)realloc(list->items, capacity * sizeof(FtpEntry));
        if (items == NULL) {
            return NULL;
        }
        list->items = items;
        list->capacity = capacity;
    }
    FtpEntry* entry = &list->items[list->count++];
    memset(entry, 0, sizeof(*entry));
    return entry;
}

int __cdecl compareEntries(const void* a, const void* b) {
    return stricmp(((const FtpEntry*)a)->name, ((const FtpEntry*)b)->name);
}

void copyName(char* out, const char* name) {
    strncpy(out, name, 255);
    out[255] = 0;
}

bool listRoot(EntryList* list) {
    pointerVector<char*>* drives = driveManager::getMountedDrives();
    for (size_t i = 0; i < drives->count(); i++) {
        char* mountPoint = stringUtility::formatString("%s:", drives->get(i));
        char* alias = driveManager::convertMountPointToMountPointAlias(mountPoint);
        free(mountPoint);
        if (alias == NULL) {
            continue;
        }
        size_t len = strlen(alias);
        if (len > 0 && alias[len - 1] == ':') {
            alias[len - 1] = 0;
        }
        FtpEntry* entry = entriesAdd(list);
        if (entry != NULL) {
            copyName(entry->name, alias);
            entry->isDir = true;
            fillDefaultTime(&entry->mtime);
        }
        free(alias);
    }
    delete drives;
    return true;
}

bool listNative(const char* native, EntryList* list) {
    char* pattern = joinNative(native, "*");
    WIN32_FIND_DATAA findData;
    HANDLE findHandle = FindFirstFileA(pattern, &findData);
    free(pattern);
    if (findHandle == INVALID_HANDLE_VALUE) {
        return true; // empty directory: FATX has no "." entries
    }
    do {
        if (strcmp(findData.cFileName, ".") == 0 || strcmp(findData.cFileName, "..") == 0) {
            continue;
        }
        FtpEntry* entry = entriesAdd(list);
        if (entry == NULL) {
            break;
        }
        copyName(entry->name, findData.cFileName);
        entry->isDir = (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        entry->size = entry->isDir ? 0 : (((uint64_t)findData.nFileSizeHigh << 32) | findData.nFileSizeLow);
        entry->mtime = findData.ftLastWriteTime;
    } while (FindNextFileA(findHandle, &findData));
    FindClose(findHandle);
    return true;
}

bool listSd(const char* native, EntryList* list) {
    EnterCriticalSection(&mSdLock);
    pointerVector<fileSystem::FileInfoDetail*>* details = fileSystem::fileGetFileInfoDetails(native);
    LeaveCriticalSection(&mSdLock);
    if (details == NULL) {
        return false;
    }
    for (size_t i = 0; i < details->count(); i++) {
        fileSystem::FileInfoDetail* detail = details->get(i);
        FtpEntry* entry = entriesAdd(list);
        if (entry == NULL) {
            break;
        }
        char* name = fileSystem::getFileName(detail->path);
        copyName(entry->name, name ? name : "");
        free(name);
        entry->isDir = detail->isDirectory;
        entry->size = detail->size;
        fileTimeFromFatx(detail->writeTime, &entry->mtime);
    }
    delete details;
    return true;
}

// Fills list with the entries of the directory, or with the single entry if
// the path names a file. Returns false if the path does not exist.
bool listPath(const char* virtualPath, EntryList* list) {
    char* native = NULL;
    PathKind kind = mapPath(virtualPath, &native);
    bool result = false;
    FtpStat st;
    if (kind == PathRoot) {
        result = listRoot(list);
    } else if (kind != PathInvalid && statPath(kind, native, &st)) {
        if (st.isDir) {
            result = kind == PathSd ? listSd(native, list) : listNative(native, list);
        } else {
            FtpEntry* entry = entriesAdd(list);
            if (entry != NULL) {
                const char* slash = strrchr(virtualPath, '/');
                copyName(entry->name, slash ? slash + 1 : virtualPath);
                entry->size = st.size;
                entry->mtime = st.mtime;
            }
            result = true;
        }
    }
    free(native);
    if (result && list->count > 1) {
        qsort(list->items, list->count, sizeof(FtpEntry), compareEntries);
    }
    return result;
}

void formatListLine(StrBuf* sb, const FtpEntry* entry, const FILETIME& now) {
    FILETIME local;
    SYSTEMTIME st;
    if (FileTimeToLocalFileTime(&entry->mtime, &local) == FALSE || FileTimeToSystemTime(&local, &st) == FALSE ||
        st.wMonth < 1 || st.wMonth > 12) {
        memset(&st, 0, sizeof(st));
        st.wYear = 2000;
        st.wMonth = 1;
        st.wDay = 1;
    }

    // "ls -l" shows the time for the last six months and the year otherwise.
    ULARGE_INTEGER a, b;
    a.LowPart = entry->mtime.dwLowDateTime;
    a.HighPart = entry->mtime.dwHighDateTime;
    b.LowPart = now.dwLowDateTime;
    b.HighPart = now.dwHighDateTime;
    const uint64_t sixMonths = (uint64_t)182 * 24 * 3600 * 10000000;
    uint64_t diff = a.QuadPart > b.QuadPart ? a.QuadPart - b.QuadPart : b.QuadPart - a.QuadPart;

    char when[8];
    if (diff < sixMonths) {
        sprintf(when, "%02u:%02u", st.wHour, st.wMinute);
    } else {
        sprintf(when, " %4u", st.wYear);
    }

    sbAppend(sb, "%s 1 xbox xbox %13I64u %s %2u %s %s\r\n", entry->isDir ? "drwxr-xr-x" : "-rw-r--r--", entry->size,
        kMonths[st.wMonth - 1], st.wDay, when, entry->name);
}

void formatMlsxFacts(char* out, int outSize, const FtpEntry* entry) {
    SYSTEMTIME st;
    if (FileTimeToSystemTime(&entry->mtime, &st) == FALSE) {
        memset(&st, 0, sizeof(st));
        st.wYear = 2000;
        st.wMonth = 1;
        st.wDay = 1;
    }
    _snprintf(out, outSize, "type=%s;size=%I64u;modify=%04u%02u%02u%02u%02u%02u;perm=%s;", entry->isDir ? "dir" : "file",
        entry->size, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, entry->isDir ? "elcdmf" : "radfw");
    out[outSize - 1] = 0;
}

// ---------------------------------------------------------------------------
// Command input

// Takes one complete line out of buf. Telnet IAC sequences (sent with ABOR)
// and control bytes in front of the command are dropped.
int takeLineFrom(char* buf, int* bufLen, char* out, int outSize) {
    int len = *bufLen;
    for (int i = 0; i < len; i++) {
        if (buf[i] != '\n') {
            continue;
        }
        int o = 0;
        bool tooLong = false;
        for (int j = 0; j < i; j++) {
            unsigned char ch = (unsigned char)buf[j];
            if (ch == 0xFF && j + 1 < i) {
                unsigned char next = (unsigned char)buf[++j];
                if (next != 0xFF) {
                    continue;
                }
            }
            if (ch == '\r' || ch == 0) {
                continue;
            }
            if (o == 0 && (ch < 0x20 || ch >= 0x80)) {
                continue;
            }
            if (o < outSize - 1) {
                out[o++] = (char)ch;
            } else {
                tooLong = true;
            }
        }
        out[o] = 0;
        memmove(buf, buf + i + 1, len - i - 1);
        *bufLen = len - i - 1;
        return tooLong ? LINE_TOO_LONG : LINE_OK;
    }
    if (len == FTP_INPUT_SIZE) {
        *bufLen = 0;
        return LINE_TOO_LONG;
    }
    return LINE_NONE;
}

// Reads what is waiting on the command socket, waiting at most timeoutMs.
// Returns 1 if data came in, 0 on timeout, -1 if the connection is gone.
int fillInput(Conn* c, int timeoutMs) {
    if (c->inLen == FTP_INPUT_SIZE) {
        return 1;
    }
    int ready = waitReadable(c->cmd, timeoutMs);
    if (ready <= 0) {
        return ready;
    }
    int received = recv(c->cmd, c->in + c->inLen, FTP_INPUT_SIZE - c->inLen, 0);
    if (received == SOCKET_ERROR || received == 0) {
        return -1;
    }
    c->inLen += received;
    return 1;
}

// Called during a transfer. Returns true if the transfer has to stop: an ABOR
// came in (it is consumed), the control connection is gone, or the server is
// shutting down. Other commands stay queued until the transfer is done.
bool pollAbort(Conn* c) {
    if (mStopRequested) {
        return true;
    }
    u_long available = 0;
    if (ioctlsocket(c->cmd, FIONREAD, &available) == SOCKET_ERROR) {
        return true;
    }
    if (available > 0 && c->inLen < FTP_INPUT_SIZE) {
        int toRead = FTP_INPUT_SIZE - c->inLen;
        if ((int)available < toRead) {
            toRead = (int)available;
        }
        int received = recv(c->cmd, c->in + c->inLen, toRead, 0);
        if (received == SOCKET_ERROR || received == 0) {
            return true;
        }
        c->inLen += received;
    }
    if (c->inLen == 0) {
        return false;
    }
    char copy[FTP_INPUT_SIZE];
    int copyLen = c->inLen;
    memcpy(copy, c->in, copyLen);
    char line[64];
    int result = takeLineFrom(copy, &copyLen, line, sizeof(line));
    if (result == LINE_NONE) {
        return false;
    }
    if (_strnicmp(line, "ABOR", 4) == 0 && (line[4] == 0 || line[4] == ' ')) {
        memcpy(c->in, copy, copyLen);
        c->inLen = copyLen;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Data connections

SOCKET openPasvSocket(sockaddr_in* bound) {
    for (int attempt = 0; attempt < FTP_PASV_PORT_COUNT; attempt++) {
        LONG n = InterlockedIncrement(&pasvPortCounter);
        u_short port = (u_short)(FTP_PASV_PORT_FIRST + ((unsigned long)n % FTP_PASV_PORT_COUNT));
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) {
            return INVALID_SOCKET;
        }
        sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons(port);
        // Set before the connection exists so the larger window can be
        // offered in the handshake; accepted sockets inherit it.
        int rcvbuf = FTP_UPLOAD_RCVBUF;
        setsockopt(s, SOL_SOCKET, SO_RCVBUF, (char*)&rcvbuf, sizeof(rcvbuf));
        if (bind(s, (sockaddr*)&addr, sizeof(addr)) == 0 && listen(s, 1) == 0) {
            int len = sizeof(*bound);
            getsockname(s, (sockaddr*)bound, &len);
            bound->sin_port = htons(port);
            return s;
        }
        closesocket(s);
    }
    return INVALID_SOCKET;
}

in_addr serverAddress(Conn* c) {
    in_addr addr = c->cmdLocal.sin_addr;
    if (addr.s_addr == 0) {
        XNADDR xnaddr;
        XNetGetTitleXnAddr(&xnaddr);
        addr = xnaddr.ina;
    }
    return addr;
}

SOCKET openDataConnection(Conn* c) {
    SOCKET data = INVALID_SOCKET;
    if (c->pasv != INVALID_SOCKET) {
        if (waitReadable(c->pasv, FTP_DATA_TIMEOUT_S * 1000) == 1) {
            sockaddr_in peer;
            int len = sizeof(peer);
            data = accept(c->pasv, (sockaddr*)&peer, &len);
        }
        closeSock(c->pasv);
    } else if (c->havePort) {
        data = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (data != INVALID_SOCKET) {
            int rcvbuf = FTP_UPLOAD_RCVBUF;
            setsockopt(data, SOL_SOCKET, SO_RCVBUF, (char*)&rcvbuf, sizeof(rcvbuf));
        }
        if (data != INVALID_SOCKET && connect(data, (sockaddr*)&c->portAddr, sizeof(c->portAddr)) != 0) {
            closeSock(data);
        }
    }
    if (data != INVALID_SOCKET) {
        setSocketBuffers(data);
    }
    return data;
}

// Receives from a data socket. prepareUploadSocket() set SO_RCVTIMEO on it,
// so a plain blocking recv is enough: one call per wake-up and no select.
// Returns bytes received, 0 at end of stream, -1 on error or timeout.
int recvData(SOCKET s, char* buffer, int size) {
    int received = recv(s, buffer, size, 0);
    return received == SOCKET_ERROR ? -1 : received;
}

// Prepares a data socket for an upload: a receive timeout for recvData, and
// a larger receive window so the sender is not held up while we are busy.
void prepareUploadSocket(SOCKET s) {
    int timeoutMs = FTP_DATA_TIMEOUT_S * 1000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&timeoutMs, sizeof(timeoutMs));
    int size = FTP_UPLOAD_RCVBUF;
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, (char*)&size, sizeof(size));
}

// ---------------------------------------------------------------------------
// Transfers

enum TransferResult { TransferOK, TransferAborted, TransferNetError, TransferDiskError, TransferNoMemory };

struct AsyncIo {
    HANDLE event;
    IO_STATUS_BLOCK iosb;
    NTSTATUS issueStatus;
    bool pending;
};

void asyncStart(AsyncIo* io, HANDLE file, bool write, void* buffer, ULONG length, uint64_t offset) {
    LARGE_INTEGER off;
    off.QuadPart = (LONGLONG)offset;
    io->iosb.Status = FTP_STATUS_PENDING;
    io->iosb.Information = 0;
    if (write) {
        io->issueStatus = NtWriteFile(file, io->event, NULL, NULL, &io->iosb, buffer, length, &off);
    } else {
        io->issueStatus = NtReadFile(file, io->event, NULL, NULL, &io->iosb, buffer, length, &off);
    }
    io->pending = true;
}

// Waits for the I/O in flight. Returns its status; *transferred is set to the
// byte count.
NTSTATUS asyncWait(AsyncIo* io, ULONG* transferred) {
    NTSTATUS status = io->issueStatus;
    if (status == FTP_STATUS_PENDING) {
        WaitForSingleObject(io->event, INFINITE);
        status = io->iosb.Status;
    }
    io->pending = false;
    *transferred = status >= 0 ? (ULONG)io->iosb.Information : 0;
    return status;
}

bool allocBuffers(uint8_t** buffers, int count, int size) {
    bool ok = true;
    for (int i = 0; i < count; i++) {
        buffers[i] = (uint8_t*)XMemAlloc(size, FTP_BUFFER_ATTRS);
        ok = ok && buffers[i] != NULL;
    }
    return ok;
}

void freeBuffers(uint8_t** buffers, int count) {
    for (int i = 0; i < count; i++) {
        if (buffers[i] != NULL) {
            XMemFree(buffers[i], FTP_BUFFER_ATTRS);
        }
    }
}

// Receives the data connection into the file, starting at offset. Uploads
// rotate through FTP_RECV_BUFFERS buffers, each with its own write, so up to
// FTP_RECV_BUFFERS - 1 writes can be in flight while the network fills the
// next buffer; one slow write no longer stops the socket being drained.
// *endOffset is set to the offset after the last byte received.
TransferResult receiveToFile(Conn* c, SOCKET data, HANDLE file, bool unbuffered, uint64_t offset, uint64_t* endOffset) {
    uint8_t* buffers[FTP_RECV_BUFFERS];
    AsyncIo io[FTP_RECV_BUFFERS];
    memset(buffers, 0, sizeof(buffers));
    memset(io, 0, sizeof(io));
    bool ready = allocBuffers(buffers, FTP_RECV_BUFFERS, FTP_RECV_CHUNK_SIZE);
    for (int i = 0; i < FTP_RECV_BUFFERS; i++) {
        io[i].event = CreateEvent(NULL, TRUE, FALSE, NULL);
        ready = ready && io[i].event != NULL;
    }
    if (!ready) {
        for (int i = 0; i < FTP_RECV_BUFFERS; i++) {
            if (io[i].event != NULL) {
                CloseHandle(io[i].event);
            }
        }
        freeBuffers(buffers, FTP_RECV_BUFFERS);
        return TransferNoMemory;
    }

    TransferResult result = TransferOK;
    int current = 0;
    bool endOfStream = false;
    ULONG transferred;
    uint64_t startOffset = offset;
    uint64_t allocated = offset;

    while (!endOfStream) {
        // The buffer about to be filled may still be being written.
        if (io[current].pending) {
            if (asyncWait(&io[current], &transferred) < 0) {
                result = TransferDiskError;
                break;
            }
        }

        int filled = 0;
        while (filled < FTP_RECV_CHUNK_SIZE) {
            int received = recvData(data, (char*)buffers[current] + filled, FTP_RECV_CHUNK_SIZE - filled);
            if (received < 0) {
                result = TransferNetError;
                break;
            }
            if (received == 0) {
                endOfStream = true;
                break;
            }
            filled += received;
        }
        if (result != TransferOK) {
            break;
        }
        if (pollAbort(c)) {
            result = TransferAborted;
            break;
        }

        if (filled > 0) {
            ULONG length = (ULONG)filled;
            if (unbuffered && (length % FTP_ALIGNMENT) != 0) {
                ULONG padded = (length + FTP_ALIGNMENT - 1) & ~(ULONG)(FTP_ALIGNMENT - 1);
                memset(buffers[current] + length, 0, padded - length);
                length = padded;
            }
            // Keep the file extended ahead of the data. A failure here is
            // not fatal: the write then extends the file itself.
            if (offset + length > allocated) {
                allocated = offset + length + FTP_PREALLOC_STEP;
                ntSetEndOfFile(file, allocated);
            }
            asyncStart(&io[current], file, true, buffers[current], length, offset);
            if (io[current].issueStatus < 0) {
                io[current].pending = false;
                result = TransferDiskError;
                break;
            }
            offset += (uint64_t)filled;
            current = (current + 1) % FTP_RECV_BUFFERS;
        }
    }

    for (int i = 0; i < FTP_RECV_BUFFERS; i++) {
        if (io[i].pending && asyncWait(&io[i], &transferred) < 0 && result == TransferOK) {
            result = TransferDiskError;
        }
        CloseHandle(io[i].event);
    }

    // Cut the file back from the preallocation (and the padding of the last
    // unbuffered write) to the bytes actually received.
    if (allocated > startOffset && ntSetEndOfFile(file, offset) < 0 && result == TransferOK) {
        result = TransferDiskError;
    }

    *endOffset = offset;
    freeBuffers(buffers, FTP_RECV_BUFFERS);
    return result;
}

// Sends the file from offset over the data connection. The disk reads the
// next buffer while the network sends the current one.
TransferResult sendFromFile(Conn* c, SOCKET data, HANDLE file, bool unbuffered, uint64_t offset) {
    uint8_t* buffers[2] = {NULL, NULL};
    AsyncIo io;
    memset(&io, 0, sizeof(io));
    io.event = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (io.event == NULL || !allocBuffers(buffers, 2, FTP_CHUNK_SIZE)) {
        if (io.event != NULL) {
            CloseHandle(io.event);
        }
        freeBuffers(buffers, 2);
        return TransferNoMemory;
    }

    uint64_t readOffset = offset;
    ULONG skip = 0;
    if (unbuffered) {
        readOffset = offset & ~(uint64_t)(FTP_ALIGNMENT - 1);
        skip = (ULONG)(offset - readOffset);
    }

    TransferResult result = TransferOK;
    int current = 0;
    asyncStart(&io, file, false, buffers[current], FTP_CHUNK_SIZE, readOffset);

    while (true) {
        ULONG got = 0;
        NTSTATUS status = asyncWait(&io, &got);
        if (status == FTP_STATUS_END_OF_FILE) {
            got = 0;
        } else if (status < 0) {
            result = TransferDiskError;
            break;
        }
        if (got == 0) {
            break;
        }
        readOffset += got;
        bool more = got == FTP_CHUNK_SIZE;
        if (more) {
            asyncStart(&io, file, false, buffers[current ^ 1], FTP_CHUNK_SIZE, readOffset);
        }

        const char* p = (const char*)buffers[current];
        int remaining = 0;
        if (got > skip) {
            p += skip;
            remaining = (int)(got - skip);
        }
        skip = skip > got ? skip - got : 0;
        while (remaining > 0) {
            int slice = remaining < FTP_SEND_SLICE ? remaining : FTP_SEND_SLICE;
            if (!sendAll(data, p, slice)) {
                result = TransferNetError;
                break;
            }
            p += slice;
            remaining -= slice;
            if (pollAbort(c)) {
                result = TransferAborted;
                break;
            }
        }
        if (result != TransferOK || !more) {
            break;
        }
        current ^= 1;
    }

    if (io.pending) {
        ULONG ignored;
        asyncWait(&io, &ignored);
    }
    CloseHandle(io.event);
    freeBuffers(buffers, 2);
    return result;
}

TransferResult sdReceiveToFile(Conn* c, SOCKET data, uint32_t fileHandle) {
    char* buffer = (char*)malloc(FTP_SEND_SLICE);
    if (buffer == NULL) {
        return TransferNoMemory;
    }
    TransferResult result = TransferOK;
    while (true) {
        int received = recvData(data, buffer, FTP_SEND_SLICE);
        if (received < 0) {
            result = TransferNetError;
            break;
        }
        if (received == 0) {
            break;
        }
        uint32_t written = 0;
        EnterCriticalSection(&mSdLock);
        bool ok = fileSystem::fileWrite(fileHandle, buffer, (uint32_t)received, written);
        LeaveCriticalSection(&mSdLock);
        if (!ok) {
            result = TransferDiskError;
            break;
        }
        if (pollAbort(c)) {
            result = TransferAborted;
            break;
        }
    }
    free(buffer);
    return result;
}

TransferResult sdSendFromFile(Conn* c, SOCKET data, uint32_t fileHandle) {
    char* buffer = (char*)malloc(FTP_SEND_SLICE);
    if (buffer == NULL) {
        return TransferNoMemory;
    }
    TransferResult result = TransferOK;
    while (true) {
        uint32_t got = 0;
        EnterCriticalSection(&mSdLock);
        bool ok = fileSystem::fileRead(fileHandle, buffer, FTP_SEND_SLICE, got);
        LeaveCriticalSection(&mSdLock);
        if (!ok) {
            result = TransferDiskError;
            break;
        }
        if (got == 0) {
            break;
        }
        if (!sendAll(data, buffer, (int)got)) {
            result = TransferNetError;
            break;
        }
        if (pollAbort(c)) {
            result = TransferAborted;
            break;
        }
    }
    free(buffer);
    return result;
}

void replyTransferResult(Conn* c, TransferResult result) {
    switch (result) {
    case TransferOK:
        reply(c, "226 Transfer complete.\r\n");
        break;
    case TransferAborted:
        reply(c, "426 Transfer aborted.\r\n");
        reply(c, "226 ABOR command successful.\r\n");
        break;
    case TransferNetError:
        reply(c, "426 Connection closed; transfer aborted.\r\n");
        break;
    case TransferDiskError:
        reply(c, "451 Local error in processing.\r\n");
        break;
    default:
        reply(c, "451 Out of memory.\r\n");
        break;
    }
}

// ---------------------------------------------------------------------------
// Commands

bool requireLogin(Conn* c) {
    if (!c->loggedIn) {
        reply(c, "530 Not logged in.\r\n");
        return false;
    }
    return true;
}

bool requireParam(Conn* c, const char* param) {
    if (*param == 0) {
        reply(c, "501 Syntax error in parameters or arguments.\r\n");
        return false;
    }
    return true;
}

// Skips "ls" style options ("-la", "-a -l") in front of a LIST path.
const char* skipListOptions(const char* param) {
    while (*param == '-') {
        while (*param && *param != ' ') {
            param++;
        }
        while (*param == ' ') {
            param++;
        }
    }
    return param;
}

void cmdList(Conn* c, const char* cmd, const char* param) {
    bool nlst = stricmp(cmd, "NLST") == 0;
    bool mlsd = stricmp(cmd, "MLSD") == 0;
    param = mlsd ? param : skipListOptions(param);
    char* target = *param ? resolveRelative(c->cwd, param) : strdup(c->cwd);

    EntryList list;
    entriesInit(&list);
    if (!listPath(target, &list)) {
        reply(c, "550 \"%s\": No such file or directory.\r\n", target);
        free(target);
        return;
    }

    StrBuf sb;
    sbInit(&sb);
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    char facts[160];
    for (int i = 0; i < list.count; i++) {
        const FtpEntry* entry = &list.items[i];
        if (nlst) {
            sbAppend(&sb, "%s\r\n", entry->name);
        } else if (mlsd) {
            formatMlsxFacts(facts, sizeof(facts), entry);
            sbAppend(&sb, "%s %s\r\n", facts, entry->name);
        } else {
            formatListLine(&sb, entry, now);
        }
    }
    entriesFree(&list);

    SOCKET data = openDataConnection(c);
    if (data == INVALID_SOCKET) {
        reply(c, "425 Can't open data connection.\r\n");
    } else {
        reply(c, "150 Opening data connection for directory listing.\r\n");
        bool ok = sb.len == 0 || sendAll(data, sb.data, sb.len);
        closeSock(data);
        if (ok) {
            reply(c, "226 Transfer complete.\r\n");
        } else {
            reply(c, "426 Connection closed; transfer aborted.\r\n");
        }
    }
    sbFree(&sb);
    free(target);
}

void cmdMlst(Conn* c, const char* param) {
    char* target = *param ? resolveRelative(c->cwd, param) : strdup(c->cwd);
    char* native = NULL;
    PathKind kind = mapPath(target, &native);
    FtpStat st;
    if (kind == PathInvalid || !statPath(kind, native, &st)) {
        reply(c, "550 \"%s\": No such file or directory.\r\n", target);
    } else {
        FtpEntry entry;
        memset(&entry, 0, sizeof(entry));
        entry.isDir = st.isDir;
        entry.size = st.size;
        entry.mtime = st.mtime;
        char facts[160];
        formatMlsxFacts(facts, sizeof(facts), &entry);
        reply(c, "250-Listing %s\r\n %s %s\r\n250 End.\r\n", target, facts, target);
    }
    free(native);
    free(target);
}

void cmdStat(Conn* c, const char* param) {
    if (*param == 0) {
        reply(c, "211-%s\r\n Logged in as %s.\r\n211 End of status.\r\n", SERVERID, c->user ? c->user : "?");
        return;
    }
    param = skipListOptions(param);
    char* target = *param ? resolveRelative(c->cwd, param) : strdup(c->cwd);
    EntryList list;
    entriesInit(&list);
    if (!listPath(target, &list)) {
        reply(c, "550 \"%s\": No such file or directory.\r\n", target);
    } else {
        StrBuf sb;
        sbInit(&sb);
        FILETIME now;
        GetSystemTimeAsFileTime(&now);
        sbAppend(&sb, "213-Status of \"%s\":\r\n", target);
        for (int i = 0; i < list.count; i++) {
            formatListLine(&sb, &list.items[i], now);
        }
        sbAppend(&sb, "213 End of status.\r\n");
        sendAll(c->cmd, sb.data, sb.len);
        sbFree(&sb);
    }
    entriesFree(&list);
    free(target);
}

void cmdRetr(Conn* c, const char* param) {
    char* target = resolveRelative(c->cwd, param);
    char* native = NULL;
    PathKind kind = mapPath(target, &native);
    uint64_t offset = c->restOffset;
    c->restOffset = 0;
    FtpStat st;

    if (kind == PathInvalid || kind == PathRoot || !statPath(kind, native, &st) || st.isDir) {
        reply(c, "550 \"%s\": No such file.\r\n", target);
    } else if (offset > st.size) {
        reply(c, "554 Restart offset beyond end of file.\r\n");
    } else if (kind == PathSd) {
        uint32_t fileHandle;
        EnterCriticalSection(&mSdLock);
        bool opened = fileSystem::fileOpen(native, fileSystem::FileModeRead, fileSystem::FileSystem, fileHandle);
        if (opened && offset) {
            fileSystem::fileSeek(fileHandle, fileSystem::FileSeekModeStart, (uint32_t)offset);
        }
        LeaveCriticalSection(&mSdLock);
        if (!opened) {
            reply(c, "550 \"%s\": Unable to open file.\r\n", target);
        } else {
            SOCKET data = openDataConnection(c);
            if (data == INVALID_SOCKET) {
                reply(c, "425 Can't open data connection.\r\n");
            } else {
                reply(c, "150 Opening BINARY mode data connection for \"%s\" (%I64u bytes).\r\n", target, st.size);
                TransferResult result = sdSendFromFile(c, data, fileHandle);
                closeSock(data);
                replyTransferResult(c, result);
            }
            EnterCriticalSection(&mSdLock);
            fileSystem::fileClose(fileHandle);
            LeaveCriticalSection(&mSdLock);
        }
    } else {
        HANDLE file = INVALID_HANDLE_VALUE;
        bool unbuffered = FTP_UNBUFFERED != 0;
        NTSTATUS status = STATUS_UNSUCCESSFUL;
        if (unbuffered) {
            status = ntOpen(native, GENERIC_READ, FILE_SHARE_READ, FTP_FILE_OPEN,
                FTP_FILE_NON_DIRECTORY_FILE | FTP_FILE_SEQUENTIAL_ONLY | FTP_FILE_NO_INTERMEDIATE_BUFFERING, &file);
        }
        if (status < 0) {
            unbuffered = false;
            status = ntOpen(native, GENERIC_READ, FILE_SHARE_READ, FTP_FILE_OPEN,
                FTP_FILE_NON_DIRECTORY_FILE | FTP_FILE_SEQUENTIAL_ONLY, &file);
        }
        if (status < 0) {
            reply(c, "550 \"%s\": Unable to open file (%08X).\r\n", target, status);
        } else {
            SOCKET data = openDataConnection(c);
            if (data == INVALID_SOCKET) {
                reply(c, "425 Can't open data connection.\r\n");
            } else {
                reply(c, "150 Opening BINARY mode data connection for \"%s\" (%I64u bytes).\r\n", target, st.size);
                int sndbuf = FTP_DOWNLOAD_SNDBUF;
                setsockopt(data, SOL_SOCKET, SO_SNDBUF, (char*)&sndbuf, sizeof(sndbuf));
                TransferResult result = sendFromFile(c, data, file, unbuffered, offset);
                closeSock(data);
                replyTransferResult(c, result);
            }
            NtClose(file);
        }
    }
    free(native);
    free(target);
}

void cmdStor(Conn* c, const char* param, bool append) {
    char* target = resolveRelative(c->cwd, param);
    char* native = NULL;
    PathKind kind = mapPath(target, &native);
    uint64_t rest = c->restOffset;
    c->restOffset = 0;

    if (kind == PathInvalid || kind == PathRoot) {
        reply(c, "553 \"%s\": Cannot create file here.\r\n", target);
    } else if (kind == PathSd) {
        uint32_t fileHandle;
        EnterCriticalSection(&mSdLock);
        bool opened = fileSystem::fileOpen(
            native, append ? fileSystem::FileModeAppend : fileSystem::FileModeWrite, fileSystem::FileSystem, fileHandle);
        LeaveCriticalSection(&mSdLock);
        if (!opened) {
            reply(c, "553 \"%s\": Unable to create file.\r\n", target);
        } else {
            SOCKET data = openDataConnection(c);
            if (data == INVALID_SOCKET) {
                reply(c, "425 Can't open data connection.\r\n");
            } else {
                reply(c, "150 Opening BINARY mode data connection for \"%s\".\r\n", target);
                prepareUploadSocket(data);
                TransferResult result = sdReceiveToFile(c, data, fileHandle);
                closeSock(data);
                replyTransferResult(c, result);
            }
            EnterCriticalSection(&mSdLock);
            fileSystem::fileClose(fileHandle);
            LeaveCriticalSection(&mSdLock);
        }
    } else {
        uint64_t offset = 0;
        if (append) {
            FtpStat st;
            if (statPath(kind, native, &st) && !st.isDir) {
                offset = st.size;
            }
        } else {
            offset = rest;
        }
        // A plain STOR replaces the file; APPE and STOR after REST keep it.
        ULONG disposition = (append || rest > 0) ? FTP_FILE_OPEN_IF : FTP_FILE_OVERWRITE_IF;
        ULONG options = FTP_FILE_NON_DIRECTORY_FILE | FTP_FILE_SEQUENTIAL_ONLY;
        bool unbuffered = FTP_UNBUFFERED != 0 && (offset % FTP_ALIGNMENT) == 0;
        HANDLE file = INVALID_HANDLE_VALUE;
        NTSTATUS status = STATUS_UNSUCCESSFUL;
        if (unbuffered) {
            status = ntOpen(native, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, disposition,
                options | FTP_FILE_NO_INTERMEDIATE_BUFFERING, &file);
        }
        if (status < 0) {
            unbuffered = false;
            status = ntOpen(native, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, disposition, options, &file);
        }
        if (status < 0) {
            reply(c, "553 \"%s\": Unable to create file (%08X).\r\n", target, status);
        } else {
            if (!append && rest > 0) {
                // Resume: everything after the restart point is replaced.
                ntSetEndOfFile(file, rest);
            }
            SOCKET data = openDataConnection(c);
            if (data == INVALID_SOCKET) {
                reply(c, "425 Can't open data connection.\r\n");
            } else {
                reply(c, "150 Opening BINARY mode data connection for \"%s\".\r\n", target);
                uint64_t endOffset = offset;
                prepareUploadSocket(data);
                TransferResult result = receiveToFile(c, data, file, unbuffered, offset, &endOffset);
                closeSock(data);
                if (!unbuffered) {
                    IO_STATUS_BLOCK iosb;
                    NtFlushBuffersFile(file, &iosb);
                }
                replyTransferResult(c, result);
            }
            NtClose(file);
        }
    }
    free(native);
    free(target);
}

void cmdSize(Conn* c, const char* param) {
    char* target = resolveRelative(c->cwd, param);
    char* native = NULL;
    PathKind kind = mapPath(target, &native);
    FtpStat st;
    if (kind == PathInvalid || !statPath(kind, native, &st) || st.isDir) {
        reply(c, "550 \"%s\": No such file.\r\n", target);
    } else {
        reply(c, "213 %I64u\r\n", st.size);
    }
    free(native);
    free(target);
}

// Parses "YYYYMMDDHHMMSS" (optionally followed by ".sss") into a UTC FILETIME.
// *rest is set to what follows the time.
bool parseFtpTime(const char* s, FILETIME* ft, const char** rest) {
    for (int i = 0; i < 14; i++) {
        if (s[i] < '0' || s[i] > '9') {
            return false;
        }
    }
    SYSTEMTIME st;
    memset(&st, 0, sizeof(st));
    st.wYear = (WORD)((s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + (s[3] - '0'));
    st.wMonth = (WORD)((s[4] - '0') * 10 + (s[5] - '0'));
    st.wDay = (WORD)((s[6] - '0') * 10 + (s[7] - '0'));
    st.wHour = (WORD)((s[8] - '0') * 10 + (s[9] - '0'));
    st.wMinute = (WORD)((s[10] - '0') * 10 + (s[11] - '0'));
    st.wSecond = (WORD)((s[12] - '0') * 10 + (s[13] - '0'));
    const char* p = s + 14;
    if (*p == '.') {
        p++;
        while (*p >= '0' && *p <= '9') {
            p++;
        }
    }
    if (*p != 0 && *p != ' ') {
        return false;
    }
    while (*p == ' ') {
        p++;
    }
    *rest = p;
    return SystemTimeToFileTime(&st, ft) != FALSE;
}

bool setModifiedTime(PathKind kind, const char* native, const FILETIME& ft) {
    if (kind != PathNative || isDriveRoot(native)) {
        return false;
    }
    HANDLE file;
    if (ntOpen(native, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, FTP_FILE_OPEN,
            FTP_FILE_SYNCHRONOUS_IO_NONALERT, &file) < 0) {
        return false;
    }
    FTP_FILE_BASIC_INFORMATION info;
    memset(&info, 0, sizeof(info)); // zero = leave unchanged
    info.LastWriteTime.LowPart = ft.dwLowDateTime;
    info.LastWriteTime.HighPart = (LONG)ft.dwHighDateTime;
    IO_STATUS_BLOCK iosb;
    NTSTATUS status = NtSetInformationFile(file, &iosb, &info, sizeof(info), FTP_FileBasicInformation);
    NtClose(file);
    return status >= 0;
}

// MDTM <path> reads the time; MDTM <time> <path> and MFMT <time> <path> set it.
void cmdMdtm(Conn* c, const char* param, bool mfmt) {
    FILETIME ft;
    const char* pathParam = param;
    bool set = parseFtpTime(param, &ft, &pathParam) && *pathParam != 0;
    if (mfmt && !set) {
        reply(c, "501 Syntax error in parameters or arguments.\r\n");
        return;
    }
    if (!set) {
        pathParam = param;
    }
    char* target = resolveRelative(c->cwd, pathParam);
    char* native = NULL;
    PathKind kind = mapPath(target, &native);
    FtpStat st;
    if (kind == PathInvalid || !statPath(kind, native, &st)) {
        reply(c, "550 \"%s\": No such file.\r\n", target);
    } else if (set) {
        if (setModifiedTime(kind, native, ft)) {
            if (mfmt) {
                reply(c, "213 Modify=%.14s; %s\r\n", param, target);
            } else {
                reply(c, "213 Modification time set.\r\n");
            }
        } else {
            reply(c, "550 \"%s\": Unable to set modification time.\r\n", target);
        }
    } else {
        SYSTEMTIME t;
        FileTimeToSystemTime(&st.mtime, &t);
        reply(c, "213 %04u%02u%02u%02u%02u%02u\r\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    }
    free(native);
    free(target);
}

bool deleteNativeTree(const char* native) {
    EntryList list;
    entriesInit(&list);
    listNative(native, &list);
    bool ok = true;
    for (int i = 0; i < list.count && ok; i++) {
        char* child = joinNative(native, list.items[i].name);
        if (list.items[i].isDir) {
            ok = deleteNativeTree(child);
        } else {
            ok = DeleteFileA(child) != FALSE;
        }
        free(child);
    }
    entriesFree(&list);
    return ok && RemoveDirectoryA(native) != FALSE;
}

void cmdDele(Conn* c, const char* param) {
    char* target = resolveRelative(c->cwd, param);
    char* native = NULL;
    PathKind kind = mapPath(target, &native);
    bool ok = false;
    if (kind == PathNative) {
        ok = DeleteFileA(native) != FALSE;
    } else if (kind == PathSd) {
        EnterCriticalSection(&mSdLock);
        ok = fileSystem::fileDelete(native);
        LeaveCriticalSection(&mSdLock);
    }
    if (ok) {
        reply(c, "250 \"%s\" deleted.\r\n", target);
    } else {
        reply(c, "550 \"%s\": Unable to delete file.\r\n", target);
    }
    free(native);
    free(target);
}

void cmdRmd(Conn* c, const char* param) {
    char* target = resolveRelative(c->cwd, param);
    char* native = NULL;
    PathKind kind = mapPath(target, &native);
    bool ok = false;
    if (kind == PathNative && !isDriveRoot(native)) {
        ok = deleteNativeTree(native);
    } else if (kind == PathSd) {
        EnterCriticalSection(&mSdLock);
        ok = fileSystem::directoryDelete(native, true);
        LeaveCriticalSection(&mSdLock);
    }
    if (ok) {
        reply(c, "250 \"%s\" removed.\r\n", target);
    } else {
        reply(c, "550 \"%s\": Unable to remove directory.\r\n", target);
    }
    free(native);
    free(target);
}

void cmdMkd(Conn* c, const char* param) {
    char* target = resolveRelative(c->cwd, param);
    char* native = NULL;
    PathKind kind = mapPath(target, &native);
    bool ok = false;
    if (kind == PathNative) {
        ok = CreateDirectoryA(native, NULL) != FALSE;
    } else if (kind == PathSd) {
        EnterCriticalSection(&mSdLock);
        ok = fileSystem::directoryCreate(native);
        LeaveCriticalSection(&mSdLock);
    }
    if (ok) {
        char quoted[600];
        quotePath(quoted, sizeof(quoted), target);
        reply(c, "257 %s created.\r\n", quoted);
    } else {
        reply(c, "550 \"%s\": Unable to create directory.\r\n", target);
    }
    free(native);
    free(target);
}

void cmdRnfr(Conn* c, const char* param) {
    char* target = resolveRelative(c->cwd, param);
    char* native = NULL;
    PathKind kind = mapPath(target, &native);
    FtpStat st;
    if ((kind == PathNative || kind == PathSd) && statPath(kind, native, &st)) {
        setStr(c->rnfrVirtual, target);
        reply(c, "350 File exists, ready for destination name.\r\n");
    } else {
        freeStr(c->rnfrVirtual);
        reply(c, "550 \"%s\": No such file or directory.\r\n", target);
    }
    free(native);
    free(target);
}

void cmdRnto(Conn* c, const char* param) {
    if (c->rnfrVirtual == NULL) {
        reply(c, "503 Bad sequence of commands. Send RNFR first.\r\n");
        return;
    }
    char* target = resolveRelative(c->cwd, param);
    char* fromNative = NULL;
    char* toNative = NULL;
    PathKind fromKind = mapPath(c->rnfrVirtual, &fromNative);
    PathKind toKind = mapPath(target, &toNative);
    bool ok = false;
    if (fromKind == PathNative && toKind == PathNative) {
        ok = MoveFileA(fromNative, toNative) != FALSE;
        if (!ok) {
            // Replace an existing file, as rename() does.
            FtpStat fromSt, toSt;
            if (statPath(fromKind, fromNative, &fromSt) && !fromSt.isDir && statPath(toKind, toNative, &toSt) &&
                !toSt.isDir && DeleteFileA(toNative) != FALSE) {
                ok = MoveFileA(fromNative, toNative) != FALSE;
            }
        }
    } else if (fromKind == PathSd && toKind == PathSd) {
        EnterCriticalSection(&mSdLock);
        ok = fileSystem::fileMove(fromNative, toNative);
        LeaveCriticalSection(&mSdLock);
    }
    if (ok) {
        reply(c, "250 Rename successful.\r\n");
    } else {
        reply(c, "553 \"%s\": Unable to rename.\r\n", target);
    }
    freeStr(c->rnfrVirtual);
    free(fromNative);
    free(toNative);
    free(target);
}

void cmdCwd(Conn* c, const char* param) {
    char* target = resolveRelative(c->cwd, param);
    char* native = NULL;
    PathKind kind = mapPath(target, &native);
    FtpStat st;
    if (kind != PathInvalid && statPath(kind, native, &st) && st.isDir) {
        setStr(c->cwd, target);
        reply(c, "250 Directory changed to \"%s\".\r\n", c->cwd);
    } else {
        reply(c, "550 \"%s\": No such directory.\r\n", target);
    }
    free(native);
    free(target);
}

void cmdXcrc(Conn* c, const char* param) {
    char* target = resolveRelative(c->cwd, param);
    char* native = NULL;
    PathKind kind = mapPath(target, &native);
    HANDLE file = INVALID_HANDLE_VALUE;
    if (kind != PathNative ||
        ntOpen(native, GENERIC_READ, FILE_SHARE_READ, FTP_FILE_OPEN,
            FTP_FILE_NON_DIRECTORY_FILE | FTP_FILE_SEQUENTIAL_ONLY | FTP_FILE_SYNCHRONOUS_IO_NONALERT, &file) < 0) {
        reply(c, "550 \"%s\": Unable to open file.\r\n", target);
    } else {
        uint8_t* buffer = (uint8_t*)malloc(FTP_SEND_SLICE);
        uint32_t crc = 0xFFFFFFFF;
        uint64_t offset = 0;
        bool ok = buffer != NULL;
        while (ok) {
            IO_STATUS_BLOCK iosb;
            LARGE_INTEGER off;
            off.QuadPart = (LONGLONG)offset;
            NTSTATUS status = NtReadFile(file, NULL, NULL, NULL, &iosb, buffer, FTP_SEND_SLICE, &off);
            if (status == FTP_STATUS_END_OF_FILE || (status >= 0 && iosb.Information == 0)) {
                break;
            }
            if (status < 0) {
                ok = false;
                break;
            }
            crc32::update(buffer, (uint32_t)iosb.Information, crc);
            offset += iosb.Information;
        }
        free(buffer);
        NtClose(file);
        if (ok) {
            reply(c, "250 %08X\r\n", crc ^ 0xFFFFFFFF);
        } else {
            reply(c, "550 \"%s\": Read error.\r\n", target);
        }
    }
    free(native);
    free(target);
}

void cmdPort(Conn* c, const char* param) {
    unsigned int h1, h2, h3, h4, p1, p2;
    if (sscanf(param, "%u,%u,%u,%u,%u,%u", &h1, &h2, &h3, &h4, &p1, &p2) != 6 || h1 > 255 || h2 > 255 || h3 > 255 ||
        h4 > 255 || p1 > 255 || p2 > 255) {
        reply(c, "501 Syntax error in parameters or arguments.\r\n");
        return;
    }
    closeSock(c->pasv);
    memset(&c->portAddr, 0, sizeof(c->portAddr));
    c->portAddr.sin_family = AF_INET;
    c->portAddr.sin_addr.S_un.S_un_b.s_b1 = (u_char)h1;
    c->portAddr.sin_addr.S_un.S_un_b.s_b2 = (u_char)h2;
    c->portAddr.sin_addr.S_un.S_un_b.s_b3 = (u_char)h3;
    c->portAddr.sin_addr.S_un.S_un_b.s_b4 = (u_char)h4;
    c->portAddr.sin_port = htons((u_short)((p1 << 8) | p2));
    c->havePort = true;
    reply(c, "200 PORT command successful.\r\n");
}

// EPRT |1|192.168.0.2|5282|
void cmdEprt(Conn* c, const char* param) {
    char delim = param[0];
    unsigned int proto = 0, h1, h2, h3, h4, port;
    char format[64];
    _snprintf(format, sizeof(format), "%c%%u%c%%u.%%u.%%u.%%u%c%%u%c", delim, delim, delim, delim);
    format[sizeof(format) - 1] = 0;
    if (delim == 0 || sscanf(param, format, &proto, &h1, &h2, &h3, &h4, &port) != 6 || h1 > 255 || h2 > 255 ||
        h3 > 255 || h4 > 255 || port > 65535 || port == 0) {
        reply(c, "501 Syntax error in parameters or arguments.\r\n");
        return;
    }
    if (proto != 1) {
        reply(c, "522 Network protocol not supported, use (1).\r\n");
        return;
    }
    closeSock(c->pasv);
    memset(&c->portAddr, 0, sizeof(c->portAddr));
    c->portAddr.sin_family = AF_INET;
    c->portAddr.sin_addr.S_un.S_un_b.s_b1 = (u_char)h1;
    c->portAddr.sin_addr.S_un.S_un_b.s_b2 = (u_char)h2;
    c->portAddr.sin_addr.S_un.S_un_b.s_b3 = (u_char)h3;
    c->portAddr.sin_addr.S_un.S_un_b.s_b4 = (u_char)h4;
    c->portAddr.sin_port = htons((u_short)port);
    c->havePort = true;
    reply(c, "200 EPRT command successful.\r\n");
}

void cmdPasv(Conn* c, bool extended) {
    closeSock(c->pasv);
    sockaddr_in bound;
    memset(&bound, 0, sizeof(bound));
    c->pasv = openPasvSocket(&bound);
    if (c->pasv == INVALID_SOCKET) {
        reply(c, "425 Can't open passive connection.\r\n");
        return;
    }
    u_short port = ntohs(bound.sin_port);
    if (extended) {
        reply(c, "229 Entering Extended Passive Mode (|||%u|)\r\n", port);
    } else {
        in_addr addr = serverAddress(c);
        reply(c, "227 Entering Passive Mode (%u,%u,%u,%u,%u,%u)\r\n", addr.S_un.S_un_b.s_b1, addr.S_un.S_un_b.s_b2,
            addr.S_un.S_un_b.s_b3, addr.S_un.S_un_b.s_b4, port >> 8, port & 0xFF);
    }
}

void cmdAvbl(Conn* c, const char* param) {
    char* target = *param ? resolveRelative(c->cwd, param) : strdup(c->cwd);
    char* native = NULL;
    PathKind kind = mapPath(target, &native);
    uint64_t totalFree = 0;
    if ((kind == PathNative || kind == PathSd) && driveManager::getTotalFreeNumberOfBytes(native, totalFree)) {
        reply(c, "213 %I64u\r\n", totalFree);
    } else {
        reply(c, "550 \"%s\": Not available.\r\n", target);
    }
    free(native);
    free(target);
}

void logout(Conn* c) {
    if (c->loggedIn) {
        c->loggedIn = false;
        _InterlockedDecrement(&activeConnections);
    }
}

// Handles one command line. Returns false when the connection has to close.
bool handleCommand(Conn* c, char* line) {
    char* param = strchr(line, ' ');
    if (param != NULL) {
        *param++ = 0;
    } else {
        param = line + strlen(line);
    }
    const char* cmd = line;

    if (!stricmp(cmd, "USER")) {
        if (!requireParam(c, param)) {
            return true;
        }
        if (c->loggedIn) {
            reply(c, "503 Already logged in. Use REIN to change users.\r\n");
            return true;
        }
        setStr(c->user, param);
        reply(c, "331 Password required for \"%s\".\r\n", c->user);
        return true;
    }
    if (!stricmp(cmd, "PASS")) {
        if (c->user == NULL) {
            reply(c, "503 Bad sequence of commands. Send USER first.\r\n");
        } else if (c->loggedIn) {
            reply(c, "503 Already logged in. Use REIN to change users.\r\n");
        } else if (stricmp(c->user, "xbox") != 0 || stricmp(param, "xbox") != 0) {
            reply(c, "530 Login incorrect.\r\n");
        } else if (xdonServer::hasConnectedClients()) {
            reply(c, "421 An XDON client is connected, FTP unavailable.\r\n");
            return false;
        } else if (_InterlockedIncrement(&activeConnections) > mMaxConnections) {
            _InterlockedDecrement(&activeConnections);
            reply(c, "421 Too many connections.\r\n");
            return false;
        } else {
            // Also racy
            xdonServer::close();
            c->loggedIn = true;
            setStr(c->cwd, "/");
            reply(c, "230 User \"%s\" logged in.\r\n", c->user);
        }
        return true;
    }
    if (!stricmp(cmd, "QUIT")) {
        reply(c, "221 Goodbye.\r\n");
        return false;
    }
    if (!stricmp(cmd, "AUTH") || !stricmp(cmd, "PBSZ") || !stricmp(cmd, "PROT") || !stricmp(cmd, "CCC")) {
        reply(c, "502 TLS is not supported.\r\n");
        return true;
    }
    if (!stricmp(cmd, "FEAT")) {
        reply(c, "211-Extensions supported:\r\n"
                 " EPRT\r\n"
                 " EPSV\r\n"
                 " MDTM\r\n"
                 " MFMT\r\n"
                 " MLST type*;size*;modify*;perm*;\r\n"
                 " REST STREAM\r\n"
                 " SIZE\r\n"
                 " TVFS\r\n"
                 " UTF8\r\n"
                 " XCRC\r\n"
                 "211 End.\r\n");
        return true;
    }
    if (!stricmp(cmd, "SYST")) {
        reply(c, "215 UNIX Type: L8\r\n");
        return true;
    }
    if (!stricmp(cmd, "NOOP")) {
        reply(c, "200 NOOP command successful.\r\n");
        return true;
    }
    if (!stricmp(cmd, "HELP")) {
        reply(c, "214 For help, please cry to mom.\r\n");
        return true;
    }
    if (!stricmp(cmd, "OPTS")) {
        if (!_strnicmp(param, "UTF8", 4)) {
            reply(c, "200 Always in UTF8 mode.\r\n");
        } else if (!_strnicmp(param, "MLST", 4)) {
            reply(c, "200 MLST OPTS type;size;modify;perm;\r\n");
        } else {
            reply(c, "501 Option not understood.\r\n");
        }
        return true;
    }
    if (!stricmp(cmd, "CLNT")) {
        reply(c, "200 Noted.\r\n");
        return true;
    }
    if (!stricmp(cmd, "REIN")) {
        logout(c);
        freeStr(c->user);
        freeStr(c->rnfrVirtual);
        c->restOffset = 0;
        reply(c, "220 Ready for new user.\r\n");
        return true;
    }
    if (!stricmp(cmd, "ABOR")) {
        closeSock(c->pasv);
        c->restOffset = 0;
        reply(c, "225 No transfer to abort.\r\n");
        return true;
    }

    if (!requireLogin(c)) {
        return true;
    }

    if (!stricmp(cmd, "PWD") || !stricmp(cmd, "XPWD")) {
        char quoted[600];
        quotePath(quoted, sizeof(quoted), c->cwd);
        reply(c, "257 %s is the current directory.\r\n", quoted);
    } else if (!stricmp(cmd, "CWD") || !stricmp(cmd, "XCWD")) {
        if (requireParam(c, param)) {
            cmdCwd(c, param);
        }
    } else if (!stricmp(cmd, "CDUP") || !stricmp(cmd, "XCUP")) {
        cmdCwd(c, "..");
    } else if (!stricmp(cmd, "TYPE")) {
        char type = (char)toupper((unsigned char)param[0]);
        if (type == 'I' || type == 'A' || type == 'L') {
            reply(c, "200 Type set to %c.\r\n", type);
        } else {
            reply(c, "504 Type not supported.\r\n");
        }
    } else if (!stricmp(cmd, "MODE")) {
        if (toupper((unsigned char)param[0]) == 'S') {
            reply(c, "200 Mode set to S.\r\n");
        } else {
            reply(c, "504 Only stream mode is supported.\r\n");
        }
    } else if (!stricmp(cmd, "STRU")) {
        if (toupper((unsigned char)param[0]) == 'F') {
            reply(c, "200 Structure set to F.\r\n");
        } else {
            reply(c, "504 Only file structure is supported.\r\n");
        }
    } else if (!stricmp(cmd, "ALLO")) {
        reply(c, "202 No storage allocation necessary.\r\n");
    } else if (!stricmp(cmd, "REST")) {
        uint64_t offset;
        if (!parseUInt64(param, offset)) {
            reply(c, "501 Syntax error in parameters or arguments.\r\n");
        } else {
            c->restOffset = offset;
            reply(c, "350 Restarting at %I64u.\r\n", offset);
        }
    } else if (!stricmp(cmd, "PORT")) {
        cmdPort(c, param);
    } else if (!stricmp(cmd, "EPRT")) {
        cmdEprt(c, param);
    } else if (!stricmp(cmd, "PASV")) {
        cmdPasv(c, false);
    } else if (!stricmp(cmd, "EPSV")) {
        if (!stricmp(param, "ALL")) {
            reply(c, "200 EPSV ALL accepted.\r\n");
        } else if (*param && strcmp(param, "1") != 0) {
            reply(c, "522 Network protocol not supported, use (1).\r\n");
        } else {
            cmdPasv(c, true);
        }
    } else if (!stricmp(cmd, "LIST") || !stricmp(cmd, "NLST") || !stricmp(cmd, "MLSD")) {
        cmdList(c, cmd, param);
    } else if (!stricmp(cmd, "MLST")) {
        cmdMlst(c, param);
    } else if (!stricmp(cmd, "STAT")) {
        cmdStat(c, param);
    } else if (!stricmp(cmd, "RETR")) {
        if (requireParam(c, param)) {
            cmdRetr(c, param);
        }
    } else if (!stricmp(cmd, "STOR") || !stricmp(cmd, "APPE")) {
        if (requireParam(c, param)) {
            cmdStor(c, param, stricmp(cmd, "APPE") == 0);
        }
    } else if (!stricmp(cmd, "SIZE")) {
        if (requireParam(c, param)) {
            cmdSize(c, param);
        }
    } else if (!stricmp(cmd, "MDTM") || !stricmp(cmd, "MFMT")) {
        if (requireParam(c, param)) {
            cmdMdtm(c, param, stricmp(cmd, "MFMT") == 0);
        }
    } else if (!stricmp(cmd, "DELE")) {
        if (requireParam(c, param)) {
            cmdDele(c, param);
        }
    } else if (!stricmp(cmd, "RMD") || !stricmp(cmd, "XRMD")) {
        if (requireParam(c, param)) {
            cmdRmd(c, param);
        }
    } else if (!stricmp(cmd, "MKD") || !stricmp(cmd, "XMKD")) {
        if (requireParam(c, param)) {
            cmdMkd(c, param);
        }
    } else if (!stricmp(cmd, "RNFR")) {
        if (requireParam(c, param)) {
            cmdRnfr(c, param);
        }
    } else if (!stricmp(cmd, "RNTO")) {
        if (requireParam(c, param)) {
            cmdRnto(c, param);
        }
    } else if (!stricmp(cmd, "XCRC")) {
        if (requireParam(c, param)) {
            cmdXcrc(c, param);
        }
    } else if (!stricmp(cmd, "AVBL")) {
        cmdAvbl(c, param);
    } else if (!stricmp(cmd, "SITE")) {
        reply(c, "202 SITE command not implemented.\r\n");
    } else {
        reply(c, "500 Command \"%s\" not understood.\r\n", cmd);
    }
    return true;
}

} // namespace

DWORD WINAPI ftpServer::connectionThread(LPVOID param) {
    Conn* c = (Conn*)malloc(sizeof(Conn));
    if (c == NULL) {
        SOCKET s = (SOCKET)param;
        closesocket(s);
        return 0;
    }
    memset(c, 0, sizeof(Conn));
    c->cmd = (SOCKET)param;
    c->pasv = INVALID_SOCKET;

    int len = sizeof(c->cmdPeer);
    getpeername(c->cmd, (sockaddr*)&c->cmdPeer, &len);
    len = sizeof(c->cmdLocal);
    getsockname(c->cmd, (sockaddr*)&c->cmdLocal, &len);
    setNoDelay(c->cmd);

    reply(c, "220-%s\r\n220-You are connecting from %u.%u.%u.%u:%u.\r\n220 Proceed with login.\r\n", SERVERID,
        c->cmdPeer.sin_addr.S_un.S_un_b.s_b1, c->cmdPeer.sin_addr.S_un.S_un_b.s_b2,
        c->cmdPeer.sin_addr.S_un.S_un_b.s_b3, c->cmdPeer.sin_addr.S_un.S_un_b.s_b4, ntohs(c->cmdPeer.sin_port));

    char line[FTP_LINE_SIZE];
    int idleMs = 0;
    while (!mStopRequested) {
        int result = takeLineFrom(c->in, &c->inLen, line, sizeof(line));
        if (result == LINE_NONE) {
            int filled = fillInput(c, FTP_POLL_MS);
            if (filled < 0) {
                break;
            }
            if (filled == 0) {
                idleMs += FTP_POLL_MS;
                if (idleMs >= FTP_COMMAND_TIMEOUT_MS) {
                    reply(c, "421 Connection timed out.\r\n");
                    break;
                }
            }
            continue;
        }
        idleMs = 0;
        if (result == LINE_TOO_LONG) {
            reply(c, "500 Command line too long.\r\n");
            continue;
        }
        if (line[0] == 0) {
            continue;
        }
        if (!handleCommand(c, line)) {
            break;
        }
    }

    logout(c);
    closeSock(c->pasv);
    closeSock(c->cmd);
    free(c->user);
    free(c->cwd);
    free(c->rnfrVirtual);
    free(c);
    return 0;
}

// Opens the listening socket on port 21. Returns INVALID_SOCKET on failure.
SOCKET openListenSocket() {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        return INVALID_SOCKET;
    }
    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(21);
    // The server is stopped and restarted around every XDON session; without
    // this the new bind can fail while the old port 21 is still lingering.
    BOOL reuse = TRUE;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (char*)&reuse, sizeof(reuse));
    if (bind(s, (sockaddr*)&addr, sizeof(addr)) != 0 || listen(s, SOMAXCONN) != 0) {
        closesocket(s);
        return INVALID_SOCKET;
    }
    return s;
}

DWORD WINAPI ftpServer::listenThread(LPVOID param) {
    while (!mStopRequested) {
        if (sListen == INVALID_SOCKET) {
            // The listening socket failed (seen when the link drops): keep
            // trying to open it again instead of leaving FTP dead.
            Sleep(1000);
            sListen = openListenSocket();
            continue;
        }
        int ready = waitReadable(sListen, FTP_POLL_MS);
        if (ready < 0) {
            utils::debugPrint("Error: FTP listen select failed: %i\n", WSAGetLastError());
            closeSock(sListen);
            continue;
        }
        if (ready == 0) {
            continue;
        }
        SOCKET incoming = accept(sListen, NULL, NULL);
        if (incoming == INVALID_SOCKET) {
            continue;
        }
        HANDLE thread = CreateThread(NULL, FTP_THREAD_STACK_SIZE, connectionThread, (LPVOID)incoming, 0, NULL);
        if (thread != NULL) {
            SetThreadPriority(thread, 2);
            CloseHandle(thread);
        } else {
            closesocket(incoming);
        }
    }
    closeSock(sListen);
    return 0;
}

bool ftpServer::init() {
    if (!mSdLockReady) {
        InitializeCriticalSection(&mSdLock);
        mSdLockReady = true;
    }

    // Already running: a second listener would orphan the first one's socket.
    if (mListenThreadHandle != NULL) {
        if (WaitForSingleObject(mListenThreadHandle, 0) == WAIT_TIMEOUT) {
            return true;
        }
        CloseHandle(mListenThreadHandle);
        mListenThreadHandle = NULL;
    }

    mStopRequested = false;
    mMaxConnections = 20;

    XSetFileCacheSize(4 * 1024 * 1024);

    // If port 21 cannot be opened now, the listener thread keeps retrying
    // instead of FTP staying off until the next reboot.
    sListen = openListenSocket();

    mListenThreadHandle = CreateThread(NULL, 0, listenThread, NULL, 0, NULL);
    if (mListenThreadHandle != NULL) {
        SetThreadPriority(mListenThreadHandle, THREAD_PRIORITY_HIGHEST);
    }
    return true;
}

void ftpServer::close() {
    mStopRequested = true;
    if (mListenThreadHandle != NULL) {
        WaitForSingleObject(mListenThreadHandle, INFINITE);
        CloseHandle(mListenThreadHandle);
        mListenThreadHandle = NULL;
    }
}

bool ftpServer::hasActiveConnections() {
    return InterlockedCompareExchange(&activeConnections, 0, 0) != 0;
}
