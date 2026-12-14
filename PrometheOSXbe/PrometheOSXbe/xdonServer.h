#pragma once

#include "socketUtility.h"
#include "XDON/structs.h"

class xdonServer
{
public:
	static bool hasConnectedClients();
	static int connectedClients();
	static unsigned long long bytesRead();
	static unsigned long long bytesWritten();
	static bool init();
	static bool isRunning();
	static void close();

	typedef struct
	{
		uint64_t sock;
		uint8_t *requestMemory;
		uint8_t *responseMemory;

		// requestMemory already holds the next request's XDONRequest header
		// (taken from the socket while looking for a Read to prefetch).
		bool headerReceived;
		// The connection broke where no error reply can be sent any more.
		bool broken;

		// Overlapped write (TCP clients only). A Write's reply is held back
		// until its NtWriteFile completes, and the next request is received
		// meanwhile. At most one write is in flight; its data stays in
		// writeMemory until it completes (requestMemory and writeMemory swap
		// on every Write). writeMemory is allocated on the first Write.
		uint8_t *writeMemory;
		HANDLE writeEvent;
		bool writePending;
		NTSTATUS writeIssueStatus;
		IO_STATUS_BLOCK writeIoStatus;

		// Read prefetch (TCP clients only). If the next request is already
		// waiting when a Read reply is about to be sent, and it is a Read
		// too, it is taken from the socket and its NtReadFile started into
		// readMemory; the disk then works while the line sends. readMemory
		// and responseMemory swap when the prefetched read is answered.
		// readMemory is allocated on the first prefetch.
		//
		// Read-ahead (for clients that wait for every reply, like
		// FATXplorer): if nothing is waiting and the Read continued the
		// previous one, the block after it is read speculatively into
		// readMemory. The next Read uses it if it asks for exactly that
		// block and no write to the device started since.
		uint8_t *readMemory;
		HANDLE readEvent;
		bool readPrefetched;  // the next request is this Read
		bool readInvalid;     // ...and it failed validation
		bool readSpeculative; // a guess: readReq* is where the next Read may go
		uint8_t readReqDevice;
		uint64_t readReqOffset;
		uint32_t readReqLength;
		LONG readWriteGeneration; // device write generation when the guess started
		NTSTATUS readIssueStatus;
		IO_STATUS_BLOCK readIoStatus;
		uint8_t lastReadDevice;
		uint64_t lastReadEnd; // offset + length of the last Read answered
		// Reads in a row that each started where the previous one ended.
		uint32_t sequentialStreak;
		uint32_t speculativeHits;
		uint32_t speculativeMisses;

		// Debug: how often NtReadFile/NtWriteFile on the async handle left
		// the I/O pending (overlapped) or finished before returning.
		uint32_t asyncOverlapped;
		uint32_t asyncImmediate;
	} XDONClientData;

private:
	static DeviceInfo mDevices[11];
	static bool mMemoryUnits[8];

	static bool WINAPI serverThread(LPVOID lParam);
	static bool WINAPI clientThread(LPVOID lParam);
	static bool isDeviceOpen(DeviceIndex device);
	static NTSTATUS openDevice(DeviceIndex device);
	static int processRequest(XDONClientData *clientData, struct sockaddr_in *sender, size_t senderSize);
	static int networkReadTCP(SOCKET sock, uint8_t* buffer, u_long bufferLen);
	static int networkSendTCP(SOCKET sock, uint8_t *buffer, int bufferLen);
	static int networkReadUDP(SOCKET sock, uint8_t *buffer, int bufferLen, struct sockaddr_in *sender);
	static int networkSendUDP(SOCKET sock, uint8_t *buffer, int bufferLen, struct sockaddr_in *sender);
	static void getDevices(XDONDevices *devices);
	static int readDevice(DeviceIndex device, uint64_t offset, uint8_t* buffer, int bufferLen);
	static int writeDevice(DeviceIndex device, uint64_t offset, uint8_t* buffer, int bufferLen);

	static XDONClientData *allocClientData(uint64_t sock);
	static void freeClientData(XDONClientData *clientData);
	static void closeDeviceHandles(DeviceIndex device);
	static NTSTATUS startAsyncIo(XDONClientData *clientData, DeviceIndex device, bool write, uint64_t offset, uint8_t *buffer, int bufferLen, HANDLE event, IO_STATUS_BLOCK *ioStatus);
	static void startWrite(XDONClientData *clientData, DeviceIndex device, uint64_t offset, uint8_t *buffer, int bufferLen);
	static NTSTATUS completeWrite(XDONClientData *clientData);
	static int finishWrite(XDONClientData *clientData);
	static int waitForWriteOrRequest(XDONClientData *clientData);
	static void prefetchNextRead(XDONClientData *clientData);
	static NTSTATUS completeRead(XDONClientData *clientData);
	static void serveRead(XDONClientData *clientData, DeviceIndex device, uint64_t offset, uint32_t length, bool prefetched);
	static bool ensureReadMemory(XDONClientData *clientData);
	static void startSpeculativeRead(XDONClientData *clientData, DeviceIndex device, uint64_t offset, uint32_t length);
	static bool takeSpeculativeRead(XDONClientData *clientData, DeviceIndex device, uint64_t offset, uint32_t length);
	static void dropSpeculativeRead(XDONClientData *clientData);
	static void noteDeviceWrite(DeviceIndex device);
};
