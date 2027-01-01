#include "Scenes/sceneManager.h"
#include "Threads/hddFormat.h"
#include "Threads/hddLockUnlock.h"
#include "XDON/definitions.h"
#include "driveManager.h"
#include "ftpServer.h"
#include "xdonServer.h"
#include "utils.h"
#include "xboxinternals.h"
#include "xmvPlayer.h"

const DWORD PHYSICAL_MEMORY_ATTRS = MAKE_XALLOC_ATTRIBUTES(
	0, FALSE, FALSE, FALSE, eXALLOCAllocatorId_GameMin,
	XALLOC_PHYSICAL_ALIGNMENT_4K,
	XALLOC_MEMPROTECT_READWRITE,
	FALSE,
	XALLOC_MEMTYPE_PHYSICAL);

const DWORD HEAP_MEMORY_ATTRS = MAKE_XALLOC_ATTRIBUTES(
	0, FALSE, FALSE, FALSE, eXALLOCAllocatorId_GameMin,
	XALLOC_ALIGNMENT_16,
	XALLOC_MEMPROTECT_READWRITE,
	FALSE,
	XALLOC_MEMTYPE_HEAP);

namespace
{
	bool mStopRequested;
	LONG mConnectedClients;
	HANDLE mBytesReadLock;
	uint64_t mBytesRead;
	HANDLE mBytesWrittenLock;
	uint64_t mBytesWritten;
	HANDLE mServerThreadHandle;
	uint64_t mListenSock;
	uint64_t mIdSock;
	LONG mClientLifecycleLock;
	xdonServer::XDONClientData mFakeClientData;
	// Bumped whenever any client starts writing to a device; a speculative
	// read started before that may hold old data and is not used.
	LONG mWriteGeneration[XDON_DEVICE_MAX];
}

DeviceInfo xdonServer::mDevices[11] = {
	{"\\Device\\Harddisk0\\partition0", INVALID_HANDLE_VALUE, NULL, INVALID_HANDLE_VALUE},
	{"\\Device\\Harddisk1\\partition0", INVALID_HANDLE_VALUE, NULL, INVALID_HANDLE_VALUE},
	{"\\Device\\MU_0", INVALID_HANDLE_VALUE, NULL, INVALID_HANDLE_VALUE},
	{"\\Device\\MU_1", INVALID_HANDLE_VALUE, NULL, INVALID_HANDLE_VALUE},
	{"\\Device\\MU_2", INVALID_HANDLE_VALUE, NULL, INVALID_HANDLE_VALUE},
	{"\\Device\\MU_3", INVALID_HANDLE_VALUE, NULL, INVALID_HANDLE_VALUE},
	{"\\Device\\MU_4", INVALID_HANDLE_VALUE, NULL, INVALID_HANDLE_VALUE},
	{"\\Device\\MU_5", INVALID_HANDLE_VALUE, NULL, INVALID_HANDLE_VALUE},
	{"\\Device\\MU_6", INVALID_HANDLE_VALUE, NULL, INVALID_HANDLE_VALUE},
	{"\\Device\\MU_7", INVALID_HANDLE_VALUE, NULL, INVALID_HANDLE_VALUE},
	{"\\Device\\CdRom0", INVALID_HANDLE_VALUE, NULL, INVALID_HANDLE_VALUE}};
bool xdonServer::mMemoryUnits[8] = {false, false, false, false, false, false, false, false};

// True if every byte in [buffer, buffer+len) is zero. Scans 8 bytes at a
// time (the old repe scasb walked one byte at a time, which was needlessly
// slow for multi-hundred-KiB responses and sat on the critical path before
// every read response was sent).
inline bool isZero(uint8_t *buffer, int len)
{
	SIZE_T remaining = (SIZE_T)len;
	while (remaining > 0 && ((SIZE_T)buffer & 3) != 0)
	{
		if (*buffer != 0)
			return false;
		buffer++;
		remaining--;
	}
	while (remaining >= 32)
	{
		const uint32_t *p = (const uint32_t *)buffer;
		if ((p[0] | p[1] | p[2] | p[3] | p[4] | p[5] | p[6] | p[7]) != 0)
			return false;
		buffer += 32;
		remaining -= 32;
	}
	while (remaining >= 4)
	{
		if (*(const uint32_t *)buffer != 0)
			return false;
		buffer += 4;
		remaining -= 4;
	}
	while (remaining > 0)
	{
		if (*buffer != 0)
			return false;
		buffer++;
		remaining--;
	}
	return true;
}

bool xdonServer::hasConnectedClients()
{
	int clients = InterlockedCompareExchange(&mConnectedClients, 0, 0);
	return clients != 0;
}

int xdonServer::connectedClients()
{
	return InterlockedCompareExchange(&mConnectedClients, 0, 0);
}

unsigned long long xdonServer::bytesRead()
{
	uint64_t bytesRead;
	WaitForSingleObject(mBytesReadLock, INFINITE);
	bytesRead = mBytesRead;
	ReleaseMutex(mBytesReadLock);
	return bytesRead;
}

unsigned long long xdonServer::bytesWritten()
{
	uint64_t bytesWritten;
	WaitForSingleObject(mBytesWrittenLock, INFINITE);
	bytesWritten = mBytesWritten;
	ReleaseMutex(mBytesWrittenLock);
	return bytesWritten;
}

bool WINAPI xdonServer::serverThread(LPVOID lParam)
{
	const timeval timeout = {0, 50000};
	fd_set fds;
	int result;
	struct sockaddr_in sender;
	mFakeClientData.sock = (SOCKET)mIdSock;
	mFakeClientData.requestMemory = (uint8_t *)XMemAlloc(XDON_REQ_MEM_SIZE, PHYSICAL_MEMORY_ATTRS);
	mFakeClientData.responseMemory = (uint8_t *)XMemAlloc(XDON_RSP_MEM_SIZE, PHYSICAL_MEMORY_ATTRS);
	while (mStopRequested == false)
	{
		FD_ZERO(&fds);
		FD_SET((SOCKET)mIdSock, &fds);
		FD_SET((SOCKET)mListenSock, &fds);
		result = select((int)max(mIdSock, mListenSock) + 1, &fds, NULL, NULL, &timeout);
		if (result == SOCKET_ERROR)
		{
			utils::debugPrint("Error waiting for sockets: %i\n", WSAGetLastError());
			break;
		}
		if (FD_ISSET(mListenSock, &fds))
		{
			if (hddLockUnlock::isActive())
			{
				utils::debugPrint("HDD is being (un)locked, ignoring request from FATXplorer");
				continue;
			}
			if (hddFormat::isActive())
			{
				utils::debugPrint("HDD is being (un)locked, ignoring request from FATXplorer");
				continue;
			}
			result = accept((SOCKET)mListenSock, NULL, NULL);
			if (result == INVALID_SOCKET)
			{
				continue;
			}
			uint64_t clientSock = result;
			u_long value = 1;
			ioctlsocket((SOCKET)clientSock, FIONBIO, &value);
			XDONClientData *clientData = allocClientData(clientSock);
			if (clientData == NULL)
			{
				socketUtility::closeSocket(clientSock);
				continue;
			}
			HANDLE clientHandler = CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)clientThread, clientData, 0, NULL);
			if (clientHandler == NULL)
			{
				freeClientData(clientData);
				socketUtility::closeSocket(clientSock);
				continue;
			}
			SetThreadPriority(clientHandler, THREAD_PRIORITY_ABOVE_NORMAL);
			CloseHandle(clientHandler);
			continue;
		}
		else if (FD_ISSET(mIdSock, &fds))
		{
			XDONRequest *request = (XDONRequest *)mFakeClientData.requestMemory;
			result = networkReadUDP((SOCKET)mFakeClientData.sock, (uint8_t *)request, sizeof(XDONRequest), &sender);
			if (result < 0)
			{
				utils::debugPrint("Error receiving UDP packet: %i\n", WSAGetLastError());
				continue;
			}
			if (hddLockUnlock::isActive())
			{
				utils::debugPrint("HDD is being (un)locked, ignoring request from FATXplorer");
				continue;
			}
			if (hddFormat::isActive())
			{
				utils::debugPrint("HDD is being formatted, ignoring request from FATXplorer");
				continue;
			}
			result = processRequest(&mFakeClientData, &sender, sizeof(sender));
			if (result < 0)
			{
				XDONResponse *response = (XDONResponse *)mFakeClientData.responseMemory;
				response->identifier = XDON_RSP_FRAME_IDENTIFIER;
				response->version = XDON_PROTOCOL_VERSION;
				response->consoleType = XDON_CONSOLE_TYPE;
				response->statusCode = result;
				result = networkSendUDP((SOCKET)mIdSock, (uint8_t *)response, sizeof(XDONResponse), &sender);
				if (result < 0)
				{
					utils::debugPrint("Error sending validation failure response: %i\n", WSAGetLastError());
				}
				continue;
			}
		}
	}
	socketUtility::closeSocket(mIdSock);
	socketUtility::closeSocket(mListenSock);
	XMemFree(mFakeClientData.requestMemory, PHYSICAL_MEMORY_ATTRS);
	XMemFree(mFakeClientData.responseMemory, PHYSICAL_MEMORY_ATTRS);
	return false;
}

bool WINAPI xdonServer::clientThread(LPVOID lParam)
{
	XDONClientData *clientData = (XDONClientData *)lParam;
	while (InterlockedCompareExchange(&mClientLifecycleLock, 1, 0) != 0)
	{
		SwitchToThread();
	}
	if (InterlockedIncrement(&mConnectedClients) == 1)
	{
		ftpServer::close();
		driveManager::unmountAllDrives();
		xmvPlayer::pause(true);
		sceneManager::lock();
		if (sceneManager::getSceneItem() != sceneItemXDONLockout)
		{
			sceneManager::pushScene(sceneItemXDONLockout);
		}
		sceneManager::unlock();
	}
	InterlockedExchange(&mClientLifecycleLock, 0);
	int result;
	while (mStopRequested == false)
	{
		if (clientData->writePending)
		{
			// Never block on the socket while a write is in flight: a client that
			// waits for each reply (FATXplorer) would never send anything more.
			result = waitForWriteOrRequest(clientData);
			if (result < 0)
			{
				utils::debugPrint("sock wait err %d %d\n", result, WSAGetLastError());
				goto cleanup;
			}
			if (result == 0)
			{
				if (finishWrite(clientData) < 0)
				{
					utils::debugPrint("Error sending write response: %i\n", WSAGetLastError());
					goto cleanup;
				}
				continue;
			}
			// The next request has started arriving: receive it while the disk works.
		}
		if (clientData->readPrefetched)
		{
			// The next request is a Read that was taken from the socket earlier
			// and whose disk read is already running (or done).
			clientData->readPrefetched = false;
			if (clientData->readInvalid)
			{
				clientData->readInvalid = false;
				result = -1; // rejected like any invalid request, below
			}
			else
			{
				serveRead(clientData, (DeviceIndex)clientData->readReqDevice, clientData->readReqOffset, clientData->readReqLength, true);
				result = 0;
			}
		}
		else
		{
			if (!clientData->headerReceived)
			{
				XDONRequest *request = (XDONRequest *)clientData->requestMemory;
				result = networkReadTCP((SOCKET)clientData->sock, (uint8_t *)request, sizeof(XDONRequest));
				if (result == -WAIT_TIMEOUT)
				{
					continue;
				}
				if (result < 0)
				{
					utils::debugPrint("sock read err %d %d\n", result, WSAGetLastError());
					goto cleanup;
				}
			}
			clientData->headerReceived = false;
			result = processRequest(clientData, NULL, 0);
		}
		if (clientData->broken)
		{
			goto cleanup;
		}
		if (result < 0)
		{
			if (result == -WAIT_TIMEOUT)
			{
				continue;
			}
			utils::debugPrint("processreq error %d", result);
			// Replies go out in request order: answer the write in flight first.
			if (finishWrite(clientData) < 0)
			{
				utils::debugPrint("Error sending write response: %i\n", WSAGetLastError());
				break;
			}
			XDONResponse *response = (XDONResponse *)clientData->responseMemory;
			response->identifier = XDON_RSP_FRAME_IDENTIFIER;
			response->version = XDON_PROTOCOL_VERSION;
			response->consoleType = XDON_CONSOLE_TYPE;
			response->statusCode = result;
			result = networkSendTCP((SOCKET)clientData->sock, (uint8_t *)response, sizeof(XDONResponse));
			if (result < 0)
			{
				utils::debugPrint("Error sending validation failure response: %i\n", WSAGetLastError());
				break;
			}
			continue;
		}
		if (WSAGetLastError() == WSAECONNRESET)
		{
			utils::debugPrint("Client disconnected");
			break;
		}
		SwitchToThread();
	}
cleanup:
	// The disk may still own writeMemory, and the drives get remounted below:
	// let the last write finish (and try to answer it) before going on.
	finishWrite(clientData);
	// Same for a prefetched or speculative read still running into readMemory.
	if ((clientData->readPrefetched && !clientData->readInvalid) || clientData->readSpeculative)
	{
		completeRead(clientData);
	}
	if (clientData->asyncOverlapped + clientData->asyncImmediate > 0)
	{
		utils::debugPrint("xdon client async I/O: %u overlapped, %u completed at once; read-ahead %u used, %u wasted\n",
						  clientData->asyncOverlapped, clientData->asyncImmediate,
						  clientData->speculativeHits, clientData->speculativeMisses);
	}
	while (InterlockedCompareExchange(&mClientLifecycleLock, 1, 0) != 0)
	{
		SwitchToThread();
	}
	if (InterlockedDecrement(&mConnectedClients) == 0)
	{
		WaitForSingleObject(mBytesReadLock, INFINITE);
		mBytesRead = 0;
		ReleaseMutex(mBytesReadLock);
		WaitForSingleObject(mBytesWrittenLock, INFINITE);
		mBytesWritten = 0;
		ReleaseMutex(mBytesWrittenLock);
		sceneManager::lock();
		if (sceneManager::getSceneItem() == sceneItemXDONLockout)
		{
			sceneManager::popScene(sceneResultNone);
		}
		sceneManager::unlock();
		// TODO There's a possibility driveMounter::startThread(true) will be used in the future, must be tracked somehow
		driveManager::mountAllDrives();
		ftpServer::init();
	}
	InterlockedExchange(&mClientLifecycleLock, 0);
	socketUtility::closeSocket(clientData->sock);
	freeClientData(clientData);
	return false;
}

xdonServer::XDONClientData *xdonServer::allocClientData(uint64_t sock)
{
	XDONClientData *clientData = (XDONClientData *)XMemAlloc(sizeof(XDONClientData), HEAP_MEMORY_ATTRS);
	if (clientData == NULL)
	{
		return NULL;
	}
	memset(clientData, 0, sizeof(XDONClientData));
	clientData->sock = sock;
	clientData->requestMemory = (uint8_t *)XMemAlloc(XDON_REQ_MEM_SIZE, PHYSICAL_MEMORY_ATTRS);
	clientData->responseMemory = (uint8_t *)XMemAlloc(XDON_RSP_MEM_SIZE, PHYSICAL_MEMORY_ATTRS);
	// Manual reset: NtWriteFile/NtReadFile clear them when the I/O starts, and
	// they stay signalled once it is done, however often they are checked.
	clientData->writeEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
	clientData->readEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
	if (clientData->requestMemory == NULL || clientData->responseMemory == NULL ||
		clientData->writeEvent == NULL || clientData->readEvent == NULL)
	{
		freeClientData(clientData);
		return NULL;
	}
	return clientData;
}

void xdonServer::freeClientData(XDONClientData *clientData)
{
	if (clientData->requestMemory != NULL)
	{
		XMemFree(clientData->requestMemory, PHYSICAL_MEMORY_ATTRS);
	}
	if (clientData->responseMemory != NULL)
	{
		XMemFree(clientData->responseMemory, PHYSICAL_MEMORY_ATTRS);
	}
	if (clientData->writeMemory != NULL)
	{
		XMemFree(clientData->writeMemory, PHYSICAL_MEMORY_ATTRS);
	}
	if (clientData->readMemory != NULL)
	{
		XMemFree(clientData->readMemory, PHYSICAL_MEMORY_ATTRS);
	}
	if (clientData->writeEvent != NULL)
	{
		CloseHandle(clientData->writeEvent);
	}
	if (clientData->readEvent != NULL)
	{
		CloseHandle(clientData->readEvent);
	}
	XMemFree(clientData, HEAP_MEMORY_ATTRS);
}

bool xdonServer::init()
{
	if (mServerThreadHandle != NULL)
	{
		if (WaitForSingleObject(mServerThreadHandle, 0) == WAIT_TIMEOUT)
		{
			return true;
		}
		CloseHandle(mServerThreadHandle);
		mServerThreadHandle = NULL;
	}
	if (mBytesReadLock != NULL)
	{
		CloseHandle(mBytesReadLock);
		mBytesReadLock = NULL;
	}
	if (mBytesWrittenLock != NULL)
	{
		CloseHandle(mBytesWrittenLock);
		mBytesWrittenLock = NULL;
	}
	mStopRequested = false;
	mBytesReadLock = CreateMutex(NULL, false, NULL);
	mBytesWrittenLock = CreateMutex(NULL, false, NULL);

	struct sockaddr_in saListen;
	memset(&saListen, 0, sizeof(SOCKADDR_IN));
	saListen.sin_family = AF_INET;
	saListen.sin_addr.S_un.S_addr = INADDR_ANY;
	saListen.sin_port = htons(1000);
	int allowReuse = 1;
	if (!socketUtility::createSocket(AF_INET, SOCK_STREAM, IPPROTO_TCP, mListenSock))
	{
		return false;
	}
	if (setsockopt((SOCKET)mListenSock, SOL_SOCKET, SO_REUSEADDR, (char *)&allowReuse, sizeof(allowReuse)) == SOCKET_ERROR)
	{
		utils::debugPrint("Error enabling XDON TCP socket reuse: %i\n", WSAGetLastError());
		socketUtility::closeSocket(mListenSock);
		return false;
	}
	if (!socketUtility::bindSocket(mListenSock, &saListen))
	{
		socketUtility::closeSocket(mListenSock);
		return false;
	}
	if (!socketUtility::listenSocket(mListenSock, SOMAXCONN))
	{
		socketUtility::closeSocket(mListenSock);
		return false;
	}

	if (!socketUtility::createSocket(AF_INET, SOCK_DGRAM, IPPROTO_UDP, mIdSock))
	{
		utils::debugPrint("Error creating XDON UDP socket: %i\n", WSAGetLastError());
		socketUtility::closeSocket(mListenSock);
		return false;
	}
	if (setsockopt((SOCKET)mIdSock, SOL_SOCKET, SO_REUSEADDR, (char *)&allowReuse, sizeof(allowReuse)) == SOCKET_ERROR)
	{
		utils::debugPrint("Error enabling XDON UDP socket reuse: %i\n", WSAGetLastError());
		socketUtility::closeSocket(mIdSock);
		socketUtility::closeSocket(mListenSock);
		return false;
	}
	int allowBroadcast = 1;
	if (setsockopt((SOCKET)mIdSock, SOL_SOCKET, SO_BROADCAST, (char *)&allowBroadcast, sizeof(allowBroadcast)) == SOCKET_ERROR)
	{
		utils::debugPrint("Error enabling XDON UDP broadcast: %i\n", WSAGetLastError());
		socketUtility::closeSocket(mIdSock);
		socketUtility::closeSocket(mListenSock);
		return false;
	}
	if (!socketUtility::bindSocket(mIdSock, &saListen))
	{
		utils::debugPrint("Error binding XDON UDP socket: %i\n", WSAGetLastError());
		socketUtility::closeSocket(mIdSock);
		socketUtility::closeSocket(mListenSock);
		return false;
	}
	mServerThreadHandle = CreateThread(0, 0, (LPTHREAD_START_ROUTINE)serverThread, 0, 0, NULL);
	if (mServerThreadHandle == NULL)
	{
		utils::debugPrint("Error creating XDON server thread: %i\n", GetLastError());
		socketUtility::closeSocket(mIdSock);
		socketUtility::closeSocket(mListenSock);
		return false;
	}
	SetThreadPriority(mServerThreadHandle, 2);
	return true;
}

bool xdonServer::isRunning()
{
	return mServerThreadHandle != NULL && WaitForSingleObject(mServerThreadHandle, 0) == WAIT_TIMEOUT;
}

void xdonServer::close()
{
	if (mServerThreadHandle != NULL)
	{
		mStopRequested = true;
		WaitForSingleObject(mServerThreadHandle, INFINITE);
		CloseHandle(mServerThreadHandle);
		for (int i = 0; i < XDON_DEVICE_MAX; i++)
		{
			closeDeviceHandles((DeviceIndex)i);
			if (mDevices[i].mutex != NULL)
			{
				CloseHandle(mDevices[i].mutex);
				mDevices[i].mutex = NULL;
			}
		}
		mServerThreadHandle = NULL;
	}
	if (mBytesReadLock != NULL)
	{
		CloseHandle(mBytesReadLock);
		mBytesReadLock = NULL;
	}
	if (mBytesWrittenLock != NULL)
	{
		CloseHandle(mBytesWrittenLock);
		mBytesWrittenLock = NULL;
	}
}

inline int xdonServer::networkReadTCP(SOCKET sock, uint8_t *outBuf, u_long outBufSize)
{
	const DWORD FLAGS = 0;
	int result;
	u_long lastRecvMs = GetTickCount(), nowMs, cycRcvd = 0, totalRcvd = 0, bytesAvailable;
	timeval timeout;
	fd_set rfds, xfds;
	WSABUF recvBuf;
	memset(&timeout, 0, sizeof(timeval));
	do
	{
		nowMs = GetTickCount();
		recvBuf.buf = (char *)outBuf + totalRcvd;
		recvBuf.len = outBufSize - totalRcvd;
		ioctlsocket(sock, FIONREAD, &bytesAvailable);
		if (bytesAvailable == 0)
		{
			timeout.tv_usec = 16666;
			FD_ZERO(&rfds);
			FD_ZERO(&xfds);
			FD_SET(sock, &rfds);
			FD_SET(sock, &xfds);
			result = select(sock + 1, &rfds, NULL, &xfds, &timeout);
			if (result == SOCKET_ERROR)
			{
				return -WSAGetLastError();
			}
			if (FD_ISSET(sock, &xfds))
			{
				return -EPIPE;
			}
			if (result == 0 || !FD_ISSET(sock, &rfds))
			{
				if ((nowMs - lastRecvMs) > 60000)
				{
					return -WAIT_TIMEOUT;
				}
				continue;
			}
		}
		result = WSARecv(sock, &recvBuf, 1, &cycRcvd, (LPDWORD)&FLAGS, NULL, NULL);
		if (result == SOCKET_ERROR)
		{
			return -WSAGetLastError();
		}
		if (cycRcvd == 0)
		{
			return -EPIPE;
		}
		lastRecvMs = GetTickCount();
		totalRcvd += cycRcvd;
	} while (totalRcvd < outBufSize);
	return totalRcvd;
}

inline int xdonServer::networkSendTCP(SOCKET sock, uint8_t *buffer, int bufferLen)
{
	// Push the response out as fast as the socket accepts, and only wait in
	// select() when the send buffer is full (WSAEWOULDBLOCK). XNet caps socket
	// buffers at 63 KiB, so a large reply always ends up waiting here for ACKs.
	int result;
	u_long sentLen = 0, cycSent = 0;
	fd_set wfds;
	timeval timeout;
	WSABUF sendBuf;
	do
	{
		sendBuf.buf = (char *)buffer + sentLen;
		sendBuf.len = bufferLen - sentLen;
		result = WSASend(sock, &sendBuf, 1, &cycSent, 0, NULL, NULL);
		if (result == SOCKET_ERROR)
		{
			int err = WSAGetLastError();
			if (err == WSAEWOULDBLOCK)
			{
				// Send buffer full: wait until it is writable again.
				timeout.tv_usec = 10000;
				FD_ZERO(&wfds);
				FD_SET(sock, &wfds);
				if (select((int)sock + 1, NULL, &wfds, NULL, &timeout) == SOCKET_ERROR)
				{
					return -WSAGetLastError();
				}
				if (!FD_ISSET(sock, &wfds))
				{
					continue;
				}
				continue;
			}
			return -err;
		}
		sentLen += cycSent;
	} while (sentLen < (u_long)bufferLen);
	return sentLen;
}

inline int xdonServer::networkReadUDP(SOCKET sock, uint8_t *outBuf, int outBufSize, struct sockaddr_in *sender)
{
	DWORD flags = 0;
	int cycRcvd = 0, totalRcvd = 0;
	int result, fromLen = sizeof(*sender);
	WSABUF recvBuf;
	recvBuf.buf = (char *)outBuf;
	recvBuf.len = outBufSize;
	result = WSARecvFrom(sock, &recvBuf, 1, (LPDWORD)&cycRcvd, &flags, (struct sockaddr *)sender, &fromLen, NULL, NULL);
	if (result < 0)
	{
		return -WSAGetLastError();
	}
	return cycRcvd;
}

inline int xdonServer::networkSendUDP(SOCKET sock, uint8_t *buffer, int bufferLen, struct sockaddr_in *sender)
{
	if (sender == NULL)
	{
		return -1;
	}
	// According to XDK docs
	if (bufferLen > 1304)
	{
		utils::debugPrint("Tried to send a huge %d bytes long UDP packet, ignoring.", bufferLen);
		return -1;
	}
	int result;
	u_long sentLen = 0;
	WSABUF sendBuf;
	sendBuf.buf = (char *)buffer;
	sendBuf.len = bufferLen;
	result = WSASendTo(sock, &sendBuf, 1, (LPDWORD)&sentLen, 0, (const sockaddr *)sender, sizeof(struct sockaddr_in), NULL, NULL);
	if (result == SOCKET_ERROR)
	{
		return -WSAGetLastError();
	}
	return (int)sentLen;
}

inline bool xdonServer::isDeviceOpen(DeviceIndex device)
{
	return mDevices[device].mutex != NULL && mDevices[device].handle != INVALID_HANDLE_VALUE;
}

NTSTATUS xdonServer::openDevice(DeviceIndex device)
{
	if (device >= XDON_DEVICE_MAX)
	{
		return -EINVAL;
	}
	struct DeviceInfo *deviceInfo = &mDevices[device];
	if (deviceInfo->mutex == NULL)
	{
		deviceInfo->mutex = CreateMutex(NULL, true, NULL);
	}
	NTSTATUS status;
	OBJECT_ATTRIBUTES objectAttrs;
	IO_STATUS_BLOCK ioStatusBlock;
	char deviceName[64];
	STRING str;
	str.Buffer = deviceName;
	str.Length = 0;
	str.MaximumLength = sizeof(deviceName) / sizeof(char) - 2;
	if (deviceInfo->handle != INVALID_HANDLE_VALUE)
	{
		NtClose(deviceInfo->handle);
		deviceInfo->handle = INVALID_HANDLE_VALUE;
	}
	RtlInitAnsiString(&str, deviceInfo->path);
	InitializeObjectAttributes(&objectAttrs, &str, OBJ_CASE_INSENSITIVE, NULL);
	status = NtOpenFile(&deviceInfo->handle, GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE, &objectAttrs, &ioStatusBlock, FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_SYNCHRONOUS_IO_NONALERT);
	if (status < 0)
	{
		deviceInfo->handle = INVALID_HANDLE_VALUE;
	}
	ReleaseMutex(deviceInfo->mutex);
	return status;
}

void xdonServer::getDevices(XDONDevices *payload)
{
	for (int i = 0; i < XDON_DEVICE_MAX; i++)
	{
		if (!isDeviceOpen((DeviceIndex)i))
		{
			if (openDevice((DeviceIndex)i) < 0)
			{
				continue;
			}
		}
		while (WaitForSingleObject(mDevices[i].mutex, 250) != WAIT_OBJECT_0)
		{
			SwitchToThread();
		}
	}
	NTSTATUS status;
	char deviceName[64];
	STRING str;
	str.Length = 0;
	str.MaximumLength = sizeof(deviceName) / sizeof(char) - 2;
	str.Buffer = deviceName;
	for (int i = 0; i < XDON_DEVICE_MUS_MAX - XDON_DEVICE_MUS_MIN; i += 2)
	{
		if (mMemoryUnits[i])
		{
			MU_CloseDeviceObject(i / 2, XDEVICE_TOP_SLOT);
			mMemoryUnits[i] = false;
		}
		status = MU_CreateDeviceObject(i / 2, XDEVICE_TOP_SLOT, &str);
		mMemoryUnits[i] = status >= 0;
		if (mMemoryUnits[i + 1])
		{
			MU_CloseDeviceObject(i / 2, XDEVICE_TOP_SLOT);
			mMemoryUnits[i + 1] = false;
		}
		status = MU_CreateDeviceObject(i / 2, XDEVICE_BOTTOM_SLOT, &str);
		mMemoryUnits[i + 1] = status >= 0;
	}
	IO_STATUS_BLOCK ioStatusBlock;
	if (mDevices[XDON_DEVICE_HARD_DISK_0].handle != INVALID_HANDLE_VALUE)
	{
		status = NtDeviceIoControlFile(mDevices[XDON_DEVICE_HARD_DISK_0].handle, NULL, NULL, NULL, &ioStatusBlock, IOCTL_DISK_GET_DRIVE_GEOMETRY, NULL, 0, &payload->hardDrive0Geometry, sizeof(DISK_GEOMETRY));
		if (status >= 0)
		{
			payload->availableDevices.hardDrive0 = true;
			ATA_PASS_THROUGH ataPassthrough;
			memset(&ataPassthrough.IdeReg, 0, sizeof(ataPassthrough.IdeReg));
			ataPassthrough.IdeReg.bCommandReg = IDE_COMMAND_IDENTIFY_DEVICE;
			ataPassthrough.DataBuffer = &payload->hardDrive0Info;
			ataPassthrough.DataBufferSize = sizeof(payload->hardDrive0Info);
			status = NtDeviceIoControlFile(mDevices[XDON_DEVICE_HARD_DISK_0].handle, NULL, NULL, NULL, &ioStatusBlock, IOCTL_IDE_PASS_THROUGH, &ataPassthrough, sizeof(ataPassthrough), &ataPassthrough, sizeof(ataPassthrough));
			if (status >= 0)
			{
				payload->hardDrive0InfoAvailable = true;
			}
		}
		else
		{
			closeDeviceHandles(XDON_DEVICE_HARD_DISK_0);
		}
	}
	if (mDevices[XDON_DEVICE_HARD_DISK_1].handle != INVALID_HANDLE_VALUE)
	{
		status = NtDeviceIoControlFile(mDevices[XDON_DEVICE_HARD_DISK_1].handle, NULL, NULL, NULL, &ioStatusBlock, IOCTL_DISK_GET_DRIVE_GEOMETRY, NULL, 0, &payload->hardDrive1Geometry, sizeof(DISK_GEOMETRY));
		if (status >= 0)
		{
			payload->availableDevices.hardDrive1 = true;
			ATA_PASS_THROUGH ataPassthrough;
			memset(&ataPassthrough.IdeReg, 0, sizeof(ataPassthrough.IdeReg));
			ataPassthrough.IdeReg.bCommandReg = IDE_COMMAND_IDENTIFY_DEVICE;
			ataPassthrough.DataBuffer = &payload->hardDrive1Info;
			ataPassthrough.DataBufferSize = sizeof(payload->hardDrive1Info);
			status = NtDeviceIoControlFile(mDevices[XDON_DEVICE_HARD_DISK_1].handle, NULL, NULL, NULL, &ioStatusBlock, IOCTL_IDE_PASS_THROUGH, &ataPassthrough, sizeof(ataPassthrough), &ataPassthrough, sizeof(ataPassthrough));
			if (status >= 0)
			{
				payload->hardDrive1InfoAvailable = true;
			}
		}
		else
		{
			closeDeviceHandles(XDON_DEVICE_HARD_DISK_1);
		}
	}
	status = NtDeviceIoControlFile(mDevices[XDON_DEVICE_MU0].handle, NULL, NULL, NULL, &ioStatusBlock, IOCTL_DISK_GET_DRIVE_GEOMETRY, NULL, 0, &payload->memoryUnit0Geometry, sizeof(DISK_GEOMETRY));
	payload->availableDevices.memoryUnit0 = status >= 0;
	status = NtDeviceIoControlFile(mDevices[XDON_DEVICE_MU1].handle, NULL, NULL, NULL, &ioStatusBlock, IOCTL_DISK_GET_DRIVE_GEOMETRY, NULL, 0, &payload->memoryUnit1Geometry, sizeof(DISK_GEOMETRY));
	payload->availableDevices.memoryUnit1 = status >= 0;
	status = NtDeviceIoControlFile(mDevices[XDON_DEVICE_MU2].handle, NULL, NULL, NULL, &ioStatusBlock, IOCTL_DISK_GET_DRIVE_GEOMETRY, NULL, 0, &payload->memoryUnit2Geometry, sizeof(DISK_GEOMETRY));
	payload->availableDevices.memoryUnit2 = status >= 0;
	status = NtDeviceIoControlFile(mDevices[XDON_DEVICE_MU3].handle, NULL, NULL, NULL, &ioStatusBlock, IOCTL_DISK_GET_DRIVE_GEOMETRY, NULL, 0, &payload->memoryUnit3Geometry, sizeof(DISK_GEOMETRY));
	payload->availableDevices.memoryUnit3 = status >= 0;
	status = NtDeviceIoControlFile(mDevices[XDON_DEVICE_MU4].handle, NULL, NULL, NULL, &ioStatusBlock, IOCTL_DISK_GET_DRIVE_GEOMETRY, NULL, 0, &payload->memoryUnit4Geometry, sizeof(DISK_GEOMETRY));
	payload->availableDevices.memoryUnit4 = status >= 0;
	status = NtDeviceIoControlFile(mDevices[XDON_DEVICE_MU5].handle, NULL, NULL, NULL, &ioStatusBlock, IOCTL_DISK_GET_DRIVE_GEOMETRY, NULL, 0, &payload->memoryUnit5Geometry, sizeof(DISK_GEOMETRY));
	payload->availableDevices.memoryUnit5 = status >= 0;
	status = NtDeviceIoControlFile(mDevices[XDON_DEVICE_MU6].handle, NULL, NULL, NULL, &ioStatusBlock, IOCTL_DISK_GET_DRIVE_GEOMETRY, NULL, 0, &payload->memoryUnit6Geometry, sizeof(DISK_GEOMETRY));
	payload->availableDevices.memoryUnit6 = status >= 0;
	status = NtDeviceIoControlFile(mDevices[XDON_DEVICE_MU7].handle, NULL, NULL, NULL, &ioStatusBlock, IOCTL_DISK_GET_DRIVE_GEOMETRY, NULL, 0, &payload->memoryUnit7Geometry, sizeof(DISK_GEOMETRY));
	payload->availableDevices.memoryUnit7 = status >= 0;
	if (mDevices[10].handle != INVALID_HANDLE_VALUE)
	{
		status = NtDeviceIoControlFile(mDevices[XDON_DEVICE_DVDROM].handle, NULL, NULL, NULL, &ioStatusBlock, IOCTL_CDROM_GET_DRIVE_GEOMETRY, NULL, 0, &payload->dvdRomGeometry, sizeof(DISK_GEOMETRY));
		payload->availableDevices.dvdRom = status >= 0;
		if (!payload->availableDevices.dvdRom)
		{
			closeDeviceHandles(XDON_DEVICE_DVDROM);
		}
	}
	for (int i = 0; i < 11; i++)
	{
		ReleaseMutex(mDevices[i].mutex);
	}
}

inline int xdonServer::readDevice(DeviceIndex device, uint64_t offset_, uint8_t *buffer, int bufferLen)
{
	NTSTATUS status;
	if (device > XDON_DEVICE_MAX)
	{
		return -EINVAL;
	}
	// This is required if FATXplorer didn't do a GetDevices call (eg. the user restarts prom after a refresh)
	if (!isDeviceOpen(device))
	{
		status = openDevice(device);
		if (status < 0)
		{
			return status;
		}
	}
	struct DeviceInfo *deviceInfo = &mDevices[device];
	while (WaitForSingleObject(mDevices[device].mutex, 250) != WAIT_OBJECT_0)
	{
		SwitchToThread();
	}
	IO_STATUS_BLOCK ioStatusBlock;
	LARGE_INTEGER offset;
	offset.QuadPart = offset_;
	status = NtReadFile(mDevices[device].handle, NULL, NULL, NULL, &ioStatusBlock, buffer, bufferLen, &offset);
	ReleaseMutex(mDevices[device].mutex);
	WaitForSingleObject(mBytesReadLock, INFINITE);
	mBytesRead += (uint64_t)ioStatusBlock.Information;
	ReleaseMutex(mBytesReadLock);
	return status;
}

inline int xdonServer::writeDevice(DeviceIndex device, uint64_t offset_, uint8_t *buffer, int bufferLen)
{
	NTSTATUS status;
	if (device > XDON_DEVICE_MAX)
	{
		return -EINVAL;
	}
	if (!isDeviceOpen(device))
	{
		status = openDevice(device);
		if (status < 0)
		{
			return status;
		}
	}
	IO_STATUS_BLOCK ioStatusBlock;
	LARGE_INTEGER offset;
	offset.QuadPart = offset_;
	while (WaitForSingleObject(mDevices[device].mutex, 250) != WAIT_OBJECT_0)
	{
		SwitchToThread();
	}
	noteDeviceWrite(device);
	status = NtWriteFile(mDevices[device].handle, NULL, NULL, NULL, &ioStatusBlock, buffer, bufferLen, &offset);
	ReleaseMutex(mDevices[device].mutex);
	WaitForSingleObject(mBytesWrittenLock, INFINITE);
	mBytesWritten += (uint64_t)ioStatusBlock.Information;
	ReleaseMutex(mBytesWrittenLock);
	return status;
}

// Callers hold the device mutex, or no client thread is running.
void xdonServer::closeDeviceHandles(DeviceIndex device)
{
	if (mDevices[device].handle != INVALID_HANDLE_VALUE)
	{
		NtClose(mDevices[device].handle);
		mDevices[device].handle = INVALID_HANDLE_VALUE;
	}
	// A write still in flight on this handle keeps its file object alive and
	// completes (or fails) normally; its client waits on its own event.
	if (mDevices[device].asyncHandle != INVALID_HANDLE_VALUE)
	{
		NtClose(mDevices[device].asyncHandle);
		mDevices[device].asyncHandle = INVALID_HANDLE_VALUE;
	}
}

/*
 * Overlapped I/O.
 *
 * The wire protocol is unchanged: one reply per request, in request order.
 * The server only stops idling. A client that waits for every reply
 * (FATXplorer) sees exactly the old behaviour; a client that sends ahead gets
 * the network and the disk working at the same time:
 *
 * - Writes: while the disk writes request N, request N+1 is received.
 * - Reads: while reply N is sent, the disk already reads request N+1, if that
 *   request was waiting in the socket (prefetchNextRead).
 *
 * Rules:
 * - At most one write and one read per client are in flight, never both: a
 *   Read is only carried out after the write in flight has been answered, and
 *   a read is only prefetched while answering a Read.
 * - Before any request other than a Write is carried out (or rejected), the
 *   write in flight is completed and answered. A Read after a Write therefore
 *   always sees the written data.
 * - While a write is in flight, the client thread never blocks on the socket
 *   (waitForWriteOrRequest).
 * - The buffer of an I/O in flight (writeMemory, readMemory) is not touched
 *   until the I/O has completed.
 */

// Starts an NtReadFile/NtWriteFile on the device's async handle. Returns
// STATUS_PENDING if it is in flight (event is signalled when ioStatus holds
// the result), otherwise its final status.
NTSTATUS xdonServer::startAsyncIo(XDONClientData *clientData, DeviceIndex device, bool write, uint64_t offset_, uint8_t *buffer, int bufferLen, HANDLE event, IO_STATUS_BLOCK *ioStatus)
{
	NTSTATUS status = STATUS_SUCCESS;
	if (!isDeviceOpen(device))
	{
		status = openDevice(device);
		if (status < 0)
		{
			return status;
		}
	}
	struct DeviceInfo *deviceInfo = &mDevices[device];
	while (WaitForSingleObject(deviceInfo->mutex, 250) != WAIT_OBJECT_0)
	{
		SwitchToThread();
	}
	if (deviceInfo->asyncHandle == INVALID_HANDLE_VALUE)
	{
		OBJECT_ATTRIBUTES objectAttrs;
		IO_STATUS_BLOCK ioStatusBlock;
		STRING str;
		RtlInitAnsiString(&str, deviceInfo->path);
		InitializeObjectAttributes(&objectAttrs, &str, OBJ_CASE_INSENSITIVE, NULL);
		// No FILE_SYNCHRONOUS_IO_*: NtReadFile/NtWriteFile may return STATUS_PENDING.
		status = NtOpenFile(&deviceInfo->asyncHandle, GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE, &objectAttrs, &ioStatusBlock, FILE_SHARE_READ | FILE_SHARE_WRITE, 0);
		if (status < 0)
		{
			deviceInfo->asyncHandle = INVALID_HANDLE_VALUE;
			utils::debugPrint("async open of %s failed: %08x\n", deviceInfo->path, status);
		}
	}
	if (status >= 0)
	{
		// The kernel copies the offset when the I/O starts; the status block
		// and the buffer must stay valid until it completes.
		LARGE_INTEGER offset;
		offset.QuadPart = offset_;
		ioStatus->Status = (NTSTATUS)STATUS_PENDING;
		ioStatus->Information = 0;
		if (write)
		{
			status = NtWriteFile(deviceInfo->asyncHandle, event, NULL, NULL, ioStatus, buffer, bufferLen, &offset);
		}
		else
		{
			status = NtReadFile(deviceInfo->asyncHandle, event, NULL, NULL, ioStatus, buffer, bufferLen, &offset);
		}
		if (status == (NTSTATUS)STATUS_PENDING)
		{
			clientData->asyncOverlapped++;
		}
		else
		{
			clientData->asyncImmediate++;
		}
	}
	// Every I/O carries its own offset, so the mutex only has to cover the
	// handle while the I/O is being started.
	ReleaseMutex(deviceInfo->mutex);
	return status;
}

void xdonServer::startWrite(XDONClientData *clientData, DeviceIndex device, uint64_t offset, uint8_t *buffer, int bufferLen)
{
	// Even a write that failed or finished at once is answered through the
	// pending path, so its reply cannot overtake an earlier one.
	noteDeviceWrite(device);
	clientData->writeIssueStatus = startAsyncIo(clientData, device, true, offset, buffer, bufferLen, clientData->writeEvent, &clientData->writeIoStatus);
	clientData->writePending = true;
}

// Waits for the write in flight and returns its final status.
NTSTATUS xdonServer::completeWrite(XDONClientData *clientData)
{
	NTSTATUS status = clientData->writeIssueStatus;
	if (status == (NTSTATUS)STATUS_PENDING)
	{
		WaitForSingleObject(clientData->writeEvent, INFINITE);
		status = clientData->writeIoStatus.Status;
	}
	if (status >= 0)
	{
		WaitForSingleObject(mBytesWrittenLock, INFINITE);
		mBytesWritten += (uint64_t)clientData->writeIoStatus.Information;
		ReleaseMutex(mBytesWrittenLock);
	}
	clientData->writePending = false;
	return status;
}

// Completes the write in flight, if any, and sends its reply.
int xdonServer::finishWrite(XDONClientData *clientData)
{
	if (!clientData->writePending)
	{
		return 0;
	}
	NTSTATUS status = completeWrite(clientData);
	if (status < 0)
	{
		utils::debugPrint("write status ERR=%08x\n", status);
	}
	XDONResponse response;
	response.identifier = XDON_RSP_FRAME_IDENTIFIER;
	response.version = XDON_PROTOCOL_VERSION;
	response.consoleType = XDON_CONSOLE_TYPE;
	response.statusCode = status;
	return networkSendTCP((SOCKET)clientData->sock, (uint8_t *)&response, sizeof(response));
}

// With a write in flight: returns 0 once it has completed, 1 as soon as the
// next request starts to arrive, or a negative error if the connection broke.
int xdonServer::waitForWriteOrRequest(XDONClientData *clientData)
{
	SOCKET sock = (SOCKET)clientData->sock;
	const timeval noWait = {0, 0};
	fd_set rfds, xfds;
	u_long bytesAvailable;
	while (mStopRequested == false)
	{
		if (clientData->writeIssueStatus != (NTSTATUS)STATUS_PENDING)
		{
			return 0;
		}
		// Sleeps at most 1 ms when the disk is still busy and no data is in.
		if (WaitForSingleObject(clientData->writeEvent, 1) == WAIT_OBJECT_0)
		{
			return 0;
		}
		if (ioctlsocket(sock, FIONREAD, &bytesAvailable) == SOCKET_ERROR)
		{
			return -WSAGetLastError();
		}
		if (bytesAvailable > 0)
		{
			return 1;
		}
		FD_ZERO(&rfds);
		FD_ZERO(&xfds);
		FD_SET(sock, &rfds);
		FD_SET(sock, &xfds);
		if (select((int)sock + 1, &rfds, NULL, &xfds, &noWait) == SOCKET_ERROR)
		{
			return -WSAGetLastError();
		}
		if (FD_ISSET(sock, &xfds))
		{
			return -EPIPE;
		}
		if (FD_ISSET(sock, &rfds))
		{
			// Readable with nothing to read: the peer closed. The request read
			// that follows reports it.
			return 1;
		}
	}
	return 0;
}

// Where a Read reply's data starts in responseMemory (and readMemory).
#define XDON_READ_DATA_OFFSET (sizeof(XDONResponse) + sizeof(XDONReadResponse))

// Called while answering a Read, before its reply is sent. If the next
// request is already waiting and is a Read, takes it from the socket and
// starts its disk read into readMemory. Anything else stays for the main loop
// (headerReceived, if its header had to be taken to find out).
void xdonServer::prefetchNextRead(XDONClientData *clientData)
{
	SOCKET sock = (SOCKET)clientData->sock;
	u_long bytesAvailable = 0;
	if (ioctlsocket(sock, FIONREAD, &bytesAvailable) == SOCKET_ERROR || bytesAvailable < sizeof(XDONRequest))
	{
		return; // nothing sent ahead (always the case for FATXplorer)
	}
	if (!ensureReadMemory(clientData))
	{
		return; // no prefetching without memory; reads stay synchronous
	}
	// There is no MSG_PEEK: the header has to be taken to see what follows.
	XDONRequest *request = (XDONRequest *)clientData->requestMemory;
	if (networkReadTCP(sock, (uint8_t *)request, sizeof(XDONRequest)) < 0)
	{
		clientData->broken = true;
		return;
	}
	if (request->identifier != XDON_REQ_FRAME_IDENTIFIER || request->version != XDON_PROTOCOL_VERSION ||
		request->command != Read)
	{
		clientData->headerReceived = true; // processRequest takes it from here
		return;
	}
	// The client sends a request in one piece, so the rest is (about to be) here.
	if (networkReadTCP(sock, clientData->requestMemory, sizeof(XDONReadRequest)) < 0)
	{
		clientData->broken = true;
		return;
	}
	XDONReadRequest *readRequest = (XDONReadRequest *)clientData->requestMemory;
	clientData->readPrefetched = true;
	if (readRequest->device >= XDON_DEVICE_MAX || readRequest->length == 0 || readRequest->length > XDON_MAX_IO_SIZE)
	{
		utils::debugPrint("bad read req off=%d len=%d!\n", readRequest->offset, readRequest->length);
		clientData->readInvalid = true;
		return;
	}
	clientData->readReqDevice = readRequest->device;
	clientData->readReqOffset = readRequest->offset;
	clientData->readReqLength = readRequest->length;
	clientData->readIssueStatus = startAsyncIo(clientData, (DeviceIndex)readRequest->device, false, readRequest->offset,
											   clientData->readMemory + XDON_READ_DATA_OFFSET, readRequest->length,
											   clientData->readEvent, &clientData->readIoStatus);
}

bool xdonServer::ensureReadMemory(XDONClientData *clientData)
{
	if (clientData->readMemory == NULL)
	{
		clientData->readMemory = (uint8_t *)XMemAlloc(XDON_RSP_MEM_SIZE, PHYSICAL_MEMORY_ATTRS);
	}
	return clientData->readMemory != NULL;
}

void xdonServer::noteDeviceWrite(DeviceIndex device)
{
	InterlockedIncrement(&mWriteGeneration[device]);
}

// Reads the block after the one just answered, in case the client asks for it
// next. Used only when nothing is waiting in the socket (see serveRead).
void xdonServer::startSpeculativeRead(XDONClientData *clientData, DeviceIndex device, uint64_t offset, uint32_t length)
{
	if (!ensureReadMemory(clientData))
	{
		return;
	}
	clientData->readSpeculative = true;
	clientData->readReqDevice = (uint8_t)device;
	clientData->readReqOffset = offset;
	clientData->readReqLength = length;
	// Taken before the read starts: a write that starts later changes it.
	clientData->readWriteGeneration = InterlockedCompareExchange(&mWriteGeneration[device], 0, 0);
	clientData->readIssueStatus = startAsyncIo(clientData, device, false, offset,
											   clientData->readMemory + XDON_READ_DATA_OFFSET, length,
											   clientData->readEvent, &clientData->readIoStatus);
}

// For a Read that just arrived: true if the speculative read is exactly this
// block and still valid (serveRead then completes and uses it). Otherwise the
// guess is waited for and dropped, and false is returned.
bool xdonServer::takeSpeculativeRead(XDONClientData *clientData, DeviceIndex device, uint64_t offset, uint32_t length)
{
	if (!clientData->readSpeculative)
	{
		return false;
	}
	if (clientData->readReqDevice == (uint8_t)device && clientData->readReqOffset == offset &&
		clientData->readReqLength == length &&
		clientData->readWriteGeneration == InterlockedCompareExchange(&mWriteGeneration[device], 0, 0))
	{
		clientData->speculativeHits++;
		return true;
	}
	dropSpeculativeRead(clientData);
	return false;
}

// Waits for a speculative read (its buffer belongs to the disk until then)
// and forgets it.
void xdonServer::dropSpeculativeRead(XDONClientData *clientData)
{
	if (clientData->readSpeculative)
	{
		completeRead(clientData);
		clientData->speculativeMisses++;
	}
}

// Waits for the prefetched or speculative read and returns its final status.
NTSTATUS xdonServer::completeRead(XDONClientData *clientData)
{
	NTSTATUS status = clientData->readIssueStatus;
	if (status == (NTSTATUS)STATUS_PENDING)
	{
		WaitForSingleObject(clientData->readEvent, INFINITE);
		status = clientData->readIoStatus.Status;
	}
	if (status >= 0)
	{
		WaitForSingleObject(mBytesReadLock, INFINITE);
		mBytesRead += (uint64_t)clientData->readIoStatus.Information;
		ReleaseMutex(mBytesReadLock);
	}
	clientData->readPrefetched = false;
	clientData->readSpeculative = false;
	return status;
}

// Reads one block (or takes the prefetched one), starts the next prefetch or
// read-ahead, and sends the reply. The reply is byte for byte what the server
// always sent.
void xdonServer::serveRead(XDONClientData *clientData, DeviceIndex device, uint64_t offset, uint32_t length, bool prefetched)
{
	NTSTATUS status;
	if (prefetched)
	{
		status = completeRead(clientData);
		// The data is in readMemory: make it the reply buffer, and let the
		// next prefetch use the old one.
		uint8_t *data = clientData->readMemory;
		clientData->readMemory = clientData->responseMemory;
		clientData->responseMemory = data;
	}
	else
	{
		status = readDevice(device, offset, clientData->responseMemory + XDON_READ_DATA_OFFSET, length);
	}

	// The disk reads the next block while this one is checked and sent: the
	// one already waiting in the socket (a client that sends ahead), or else,
	// for a client reading sequentially, the block after this one.
	prefetchNextRead(clientData);
	// Guess only once two reads in a row continued the previous one: a file
	// read in one or two requests (small files, FAT, directories) never
	// costs a wasted read, and a big file only misses out on its first blocks.
	if (clientData->lastReadDevice == (uint8_t)device && clientData->lastReadEnd == offset)
	{
		clientData->sequentialStreak++;
	}
	else
	{
		clientData->sequentialStreak = 0;
	}
	clientData->lastReadDevice = (uint8_t)device;
	clientData->lastReadEnd = offset + length;
	if (status >= 0 && clientData->sequentialStreak >= 2 && !clientData->readPrefetched && !clientData->headerReceived && !clientData->broken)
	{
		startSpeculativeRead(clientData, device, offset + length, length);
	}

	XDONResponse *response = (XDONResponse *)clientData->responseMemory;
	XDONReadResponse *payload = (XDONReadResponse *)(clientData->responseMemory + sizeof(XDONResponse));
	response->identifier = XDON_RSP_FRAME_IDENTIFIER;
	response->version = XDON_PROTOCOL_VERSION;
	response->consoleType = 0;
	response->statusCode = status;
	memset(payload, 0, sizeof(XDONReadResponse));
	int size = (int)XDON_READ_DATA_OFFSET;
	if (status >= 0)
	{
		payload->length = isZero(payload->data, length) ? 0 : length;
		payload->uncompressedLength = payload->length;
		size += payload->length;
	}
	else
	{
		utils::debugPrint("read status ERR=%d off=%d len=%d\n", status, offset, length);
	}
	if (networkSendTCP((SOCKET)clientData->sock, clientData->responseMemory, size) < 0)
	{
		utils::debugPrint("Error sending response to the client: %i\n", WSAGetLastError());
		clientData->broken = true;
	}
}

int xdonServer::processRequest(XDONClientData *clientData, sockaddr_in *sender, size_t senderSize)
{
	XDONRequest *request = (XDONRequest *)clientData->requestMemory;
	if (request->identifier != XDON_REQ_FRAME_IDENTIFIER)
	{
		utils::debugPrint("Invalid frame identifier received!\n");
		return -EINVAL;
	}
	if (request->version != XDON_PROTOCOL_VERSION)
	{
		utils::debugPrint("Unsupported XDON protocol!\n");
		return -EINVAL;
	}
	if (sender != NULL && request->command != Identify)
	{
		utils::debugPrint("UDP only supports identify commands!\n");
		return -EINVAL;
	}
	int requestSize;
	uint8_t command = request->command;
	switch (command)
	{
	case Identify:
	case GetDevices:
		requestSize = 0;
		break;
	case Read:
		requestSize = sizeof(XDONReadRequest);
		break;
	case Write:
		requestSize = sizeof(XDONWriteRequest);
		break;
	case WriteSame:
		requestSize = sizeof(XDONWriteSameRequest);
		break;
	case ATACommand:
		requestSize = sizeof(XDONATACommandRequest);
		break;
	case RebootShutdown:
		requestSize = sizeof(XDONRebootShutdownRequest);
		break;
	default:
		utils::debugPrint("Unknown command: %d!\n", request->command);
		return -1;
	}
	if (requestSize > 0)
	{
		int result = networkReadTCP((SOCKET)clientData->sock, clientData->requestMemory, requestSize);
		if (result < 0)
		{
			return result == -WAIT_TIMEOUT ? result : -1;
		}
	}
	// Anything but another Write waits for the write in flight and its reply.
	if (command != Write && finishWrite(clientData) < 0)
	{
		return -1;
	}
	// A read-ahead only serves a Read; anything else waits for it and drops it
	// (a Write cannot start before the read-ahead's buffer is free anyway).
	if (command != Read)
	{
		dropSpeculativeRead(clientData);
	}
	int offset = sizeof(XDONResponse);
	XDONResponse *response = (XDONResponse *)clientData->responseMemory;
	response->identifier = XDON_RSP_FRAME_IDENTIFIER;
	response->version = XDON_PROTOCOL_VERSION;
	response->consoleType = 0;
	switch (command)
	{
	case Identify:
	{
		XDONIdentity *payload = (XDONIdentity *)(clientData->responseMemory + offset);
		offset += sizeof(XDONIdentity);
		payload->xdonVersion = 1;
		payload->kernelVersion.major = 0x69;
		payload->kernelVersion.minor = 0x420;
		payload->kernelVersion.build = 0x4b45;
		payload->kernelVersion.qfe = 0x4b57;
		payload->hardwareInfo.flags = 0x50524f4d;
		payload->hardwareInfo.gpuRevision = 1;
		payload->hardwareInfo.mcpRevision = 1;
		payload->maxIOSize = XDON_MAX_IO_SIZE;
		response->statusCode = STATUS_SUCCESS;
		break;
	}
	case GetDevices:
	{
		XDONDevices *payload = (XDONDevices *)(clientData->responseMemory + offset);
		offset += sizeof(XDONDevices);
		memset(payload, 0, sizeof(XDONDevices));
		getDevices(payload);
		response->statusCode = STATUS_SUCCESS;
		break;
	}
	case Read:
	{
		XDONReadRequest *request = (XDONReadRequest *)clientData->requestMemory;
		if (request->device >= XDON_DEVICE_MAX || request->length == 0 || request->length > XDON_MAX_IO_SIZE)
		{
			utils::debugPrint("bad read req off=%d len=%d!\n", request->offset, request->length);
			return -1;
		}
		// Reads over TCP only (UDP accepts nothing but Identify); serveRead
		// sends the reply itself. Copy the request first: serveRead may
		// receive the next one into requestMemory.
		DeviceIndex device = (DeviceIndex)request->device;
		uint64_t readOffset = request->offset;
		uint32_t length = request->length;
		bool ahead = takeSpeculativeRead(clientData, device, readOffset, length);
		serveRead(clientData, device, readOffset, length, ahead);
		return 0;
	}
	case Write:
	{
		XDONWriteRequest *request = (XDONWriteRequest *)clientData->requestMemory;
		if (request->device >= XDON_DEVICE_MAX || request->length == 0 || request->length > XDON_MAX_IO_SIZE)
		{
			utils::debugPrint("bad write req off=%d len=%d!\n", request->offset, request->length);
			return -1;
		}
		int result = networkReadTCP((SOCKET)clientData->sock, request->data, request->length);
		if (result < 0)
		{
			utils::debugPrint("err read wdata\n", request->offset, request->length);
			return result == -WAIT_TIMEOUT ? result : -1;
		}
		// The payload is in; now the previous write (if any) must be done before
		// this one starts, and its reply goes out first.
		if (finishWrite(clientData) < 0)
		{
			return -1;
		}
		// The second buffer is only needed by clients that write (a mount's
		// read-only connections never allocate it).
		if (clientData->writeMemory == NULL)
		{
			clientData->writeMemory = (uint8_t *)XMemAlloc(XDON_REQ_MEM_SIZE, PHYSICAL_MEMORY_ATTRS);
		}
		if (clientData->writeMemory == NULL)
		{
			// Out of memory: write synchronously, as before.
			response->statusCode = writeDevice((DeviceIndex)request->device, request->offset, request->data, request->length);
			if (response->statusCode < 0)
			{
				utils::debugPrint("write status ERR=%d off=%d len=%d\n", response->statusCode, request->offset, request->length);
			}
			break;
		}
		// Hand this buffer to the disk and receive the next request into the
		// other one. The reply is sent by finishWrite once the write completes.
		uint8_t *data = clientData->requestMemory;
		clientData->requestMemory = clientData->writeMemory;
		clientData->writeMemory = data;
		request = (XDONWriteRequest *)data;
		startWrite(clientData, (DeviceIndex)request->device, request->offset, request->data, request->length);
		return 0;
	}
	case WriteSame:
	{
		XDONWriteSameRequest *request = (XDONWriteSameRequest *)clientData->requestMemory;
		if (request->device >= XDON_DEVICE_MAX || request->length == 0 || request->length > XDON_MAX_IO_SIZE)
		{
			utils::debugPrint("bad write same req off=%d val=%d len=%d!\n", request->offset, request->value, request->length);
			return -1;
		}
		uint8_t value = request->value;
		int size = request->length;
		uint64_t offset = request->offset;
		memset(clientData->requestMemory, value, size);
		response->statusCode = writeDevice((DeviceIndex)request->device, offset, (uint8_t *)request, size);
		break;
	}
	case ATACommand:
	{
		XDONATACommandRequest *request = (XDONATACommandRequest *)clientData->requestMemory;
		if (request->length > XDON_MAX_IO_SIZE)
		{
			return -1;
		}
		if (request->registers.bHostSendsData && request->length > 0)
		{
			int result = networkReadTCP((SOCKET)clientData->sock, request->data, request->length);
			if (result < 0)
			{
				return result == -WAIT_TIMEOUT ? result : -1;
			}
		}
		XDONATACommandResponse *payload = (XDONATACommandResponse *)(clientData->responseMemory + offset);
		memset(payload, 0, sizeof(XDONATACommandResponse));
		ATA_PASS_THROUGH ataPassthrough;
		memcpy(&ataPassthrough.IdeReg, &request->registers, sizeof(request->registers));
		ataPassthrough.DataBuffer = request->registers.bHostSendsData ? request->data : payload->data;
		ataPassthrough.DataBufferSize = request->length;
		IO_STATUS_BLOCK ioStatusBlock;
		// The drive select bit picks the disk: master is hard disk 0, slave hard disk 1.
		DeviceIndex disk = (request->registers.bDriveHeadReg & 0x10) ? XDON_DEVICE_HARD_DISK_1 : XDON_DEVICE_HARD_DISK_0;
		if (mDevices[disk].handle == INVALID_HANDLE_VALUE)
		{
			response->statusCode = STATUS_DEVICE_DOES_NOT_EXIST;
			break;
		}
		// An ATA command may write anywhere on the disk.
		noteDeviceWrite(disk);
		response->statusCode = NtDeviceIoControlFile(mDevices[disk].handle, NULL, NULL, NULL, &ioStatusBlock, IOCTL_IDE_PASS_THROUGH, &ataPassthrough, sizeof(ataPassthrough), &ataPassthrough, sizeof(ataPassthrough));
		if (response->statusCode >= 0)
		{
			// A command that failed is answered with the status alone, as XDON does.
			memcpy(&payload->registers, &ataPassthrough.IdeReg, sizeof(ataPassthrough.IdeReg));
			offset += sizeof(XDONATACommandResponse) + (request->registers.bHostSendsData ? 0 : request->length);
		}
		break;
	}
	case RebootShutdown:
	{
		// TODO Send response before XDON goes offline
		XDONRebootShutdownRequest *request = (XDONRebootShutdownRequest *)clientData->requestMemory;
		response->statusCode = 0;
		switch (request->action)
		{
		case 1:
			HalReturnToFirmware(RETURN_FIRMWARE_REBOOT);
			break;
		case 2:
			HalReturnToFirmware(RETURN_FIRMWARE_QUICK_REBOOT);
			break;
		case 3:
			HalReturnToFirmware(RETURN_FIRMWARE_HARD);
			break;
		case 4:
			HalReturnToFirmware(RETURN_FIRMWARE_FATAL);
			break;
		default:
			HalReturnToFirmware(RETURN_FIRMWARE_HALT);
			break;
		}
		break;
	}
	default: // Unreachable
		return -1;
	}
	if (sender == NULL)
	{
		if (networkSendTCP((SOCKET)clientData->sock, clientData->responseMemory, offset) < 0)
		{
			utils::debugPrint("Error sending response to the client: %i\n", WSAGetLastError());
		}
	}
	else
	{
		if (networkSendUDP((SOCKET)clientData->sock, clientData->responseMemory, offset, sender) < 0)
		{
			utils::debugPrint("Error sending UDP response to the client: %i\n", WSAGetLastError());
		}
	}
	return 0;
}
