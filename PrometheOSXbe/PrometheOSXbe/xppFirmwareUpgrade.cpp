#include "xppFirmwareUpgrade.h"
#include "utils.h"
#include <xtl.h>

typedef struct XBOX_SHA_CTX
{
    unsigned char *opaque[116];
} XBOX_SHA_CTX, *pXBOX_SHA_CTX;

#ifdef RXDK
static inline void XcSHAInit(pXBOX_SHA_CTX ctx) { XcSHAInit((PUCHAR)ctx); }
static inline void XcSHAUpdate(pXBOX_SHA_CTX ctx, unsigned char *data, unsigned long len) { XcSHAUpdate((PUCHAR)ctx, data, len); }
static inline void XcSHAFinal(pXBOX_SHA_CTX ctx, unsigned char *digestOut) { XcSHAFinal((PUCHAR)ctx, digestOut); }
#else
extern "C"
{
    __declspec(dllimport) void __stdcall XcSHAInit(pXBOX_SHA_CTX);
    __declspec(dllimport) void __stdcall XcSHAUpdate(pXBOX_SHA_CTX, unsigned char *data, unsigned long len);
    __declspec(dllimport) void __stdcall XcSHAFinal(pXBOX_SHA_CTX, unsigned char *digestOut);
}
#endif

const int BUFFER_HEAP_ATTRS =
    MAKE_XALLOC_ATTRIBUTES(0, FALSE, FALSE, FALSE, eXALLOCAllocatorId_GameMin, XALLOC_ALIGNMENT_16,
                           XALLOC_MEMPROTECT_READWRITE, FALSE, XALLOC_MEMTYPE_HEAP);

const int READ_BUF_LEN = 64 * 1024;

xppFirmwareUpgradeStartRequest::xppFirmwareUpgradeStartRequest(XNADDR *xna, const unsigned char *dstMac,
                                                               const char *firmwareBinPath)
    : xppCommand(xna, dstMac)
{
    HANDLE firmwareBin = CreateFileA(firmwareBinPath, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (firmwareBin == INVALID_HANDLE_VALUE)
    {
        ASSERT(true) // todo
    }
    XBOX_SHA_CTX shaCtx;
    XcSHAInit(&shaCtx);
    unsigned char *readBuffer = (unsigned char *)XMemAlloc(READ_BUF_LEN, BUFFER_HEAP_ATTRS);
    this->fileSize = 0;
    unsigned long readBytes = 0;
    for (;;)
    {
        if (!ReadFile(firmwareBin, readBuffer, READ_BUF_LEN, &readBytes, NULL))
        {
            ASSERT(true) // todo
        }
        if (readBytes == 0)
        {
            break;
        }
        this->fileSize += readBytes;
        XcSHAUpdate(&shaCtx, readBuffer, readBytes);
    }
    XMemFree(readBuffer, BUFFER_HEAP_ATTRS);
    XcSHAFinal(&shaCtx, this->shaHash);
    SetFilePointer(firmwareBin, 0, NULL, FILE_BEGIN);
    this->file = firmwareBin;
    this->cancelOngoing = true;
}

xppFirmwareUpgradeStartRequest::~xppFirmwareUpgradeStartRequest()
{
    CloseHandle(this->file);
    this->file = NULL;
}

const int CANCEL_ONGOING_OFFSET = 0;
const int FILE_SIZE_OFFSET = 1;
const int SHA_HASH_OFFSET = 5;
const int FW_UPGRADE_REQ_PAD_OFFSET = SHA_HASH_OFFSET + 20;
const int FW_UPGRADE_REQ_PAD = FW_UPGRADE_REQ_PAD_OFFSET % 4;

unsigned long xppFirmwareUpgradeStartRequest::len()
{
    return xppCommand::AlignTo4(FW_UPGRADE_REQ_PAD_OFFSET + FW_UPGRADE_REQ_PAD);
}

void xppFirmwareUpgradeStartRequest::writePayload(unsigned char *buf)
{
    *(buf + CANCEL_ONGOING_OFFSET) = this->cancelOngoing;
    unsigned long *fileSize = (unsigned long *)(buf + FILE_SIZE_OFFSET);
    *fileSize = htonl(this->fileSize);
    memcpy(buf + SHA_HASH_OFFSET, this->shaHash, 20);
    memset(buf + FW_UPGRADE_REQ_PAD_OFFSET, 0x00, FW_UPGRADE_REQ_PAD);
}

xppFirmwareUpgradeStartResponse::xppFirmwareUpgradeStartResponse(const unsigned char *buf) : xppCommand()
{
    this->resultCode = (xppFirmwareUpgradeResult)buf[0];
}

const int PAYLOAD_BUF_LEN = 982; // this protocol was not designed to transfer files
const int FILE_OFFSET_OFFSET = 0;
const int PAYLOAD_SIZE_OFFSET = 4;
const int PAYLOAD_OFFSET = 6;

xppFirmwareUpgradeChunkRequest::xppFirmwareUpgradeChunkRequest(XNADDR *xna, const unsigned char *dstMac, HANDLE f)
    : xppCommand(xna, dstMac)
{
    this->data = (unsigned char *)XMemAlloc(PAYLOAD_BUF_LEN, BUFFER_HEAP_ATTRS);
    this->offset = SetFilePointer(f, 0, NULL, FILE_CURRENT);
    if (this->offset == INVALID_SET_FILE_POINTER)
    {
        ASSERT(true) // TODO
    }
    this->size = 0;
    unsigned long read = 0;
    while (this->size < PAYLOAD_BUF_LEN)
    {
        if (!ReadFile(f, this->data + this->size, PAYLOAD_BUF_LEN - this->size, &read, NULL))
        {
            ASSERT(true) // todo
        }
        if (read == 0)
        {
            break;
        }
        this->size += (unsigned short)read;
    }
    XBOX_SHA_CTX shaCtx;
    XcSHAInit(&shaCtx);
    XcSHAUpdate(&shaCtx, this->data, this->size);
    XcSHAFinal(&shaCtx, this->shaHash);
}

unsigned long xppFirmwareUpgradeChunkRequest::len()
{
    return xppCommand::AlignTo4(PAYLOAD_OFFSET + this->size + 20);
}

xppFirmwareUpgradeChunkRequest::~xppFirmwareUpgradeChunkRequest()
{
    if (this->data != NULL)
    {
        XMemFree(this->data, BUFFER_HEAP_ATTRS);
    }
}

void xppFirmwareUpgradeChunkRequest::writePayload(unsigned char *buf)
{
    unsigned long *offset = (unsigned long *)(buf + FILE_OFFSET_OFFSET);
    *offset = htonl(this->offset);
    unsigned short *size = (unsigned short *)(buf + PAYLOAD_SIZE_OFFSET);
    *size = htons(this->size);
    memcpy(buf + PAYLOAD_OFFSET, this->data, this->size);
    memcpy(buf + PAYLOAD_OFFSET + this->size, this->shaHash, 20);
}

xppFirmwareUpgradeChunkResponse::xppFirmwareUpgradeChunkResponse(const unsigned char *buf)
{
    this->resultCode = (xppFirmwareUpgradeResult)buf[0];
}

xppFirmwareUpgradeCommitResponse::xppFirmwareUpgradeCommitResponse(const unsigned char *buf)
{
    this->resultCode = (xppFirmwareUpgradeResult)buf[0];
}