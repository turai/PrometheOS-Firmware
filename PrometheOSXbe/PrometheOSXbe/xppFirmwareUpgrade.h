#pragma once

#include "xppCommand.h"

enum xppFirmwareUpgradeResult
{
    fwupgOk = 0x00,
    fwupgUpgradeInProgress = 0x01,
    fwupgNoUpgradeInProgress = 0x02,
    fwupgCouldntCreateTempFile = 0x03,
    fwupgNotEnoughFreeSpace = 0x04,
    fwupgLengthMismatch = 0x05,
    fwupgChecksumMismatch = 0x06,
    fwupgWriteError = 0x07,
    fwupgInvalidOrMalformedBinary = 0x08,
    fwupgInternalError = 0xfe,
    fwupgUnknown = 0xff,
};

class xppFirmwareUpgradeStartRequest : public xppCommand
{
  public:
    OPCODE_R(xppCommandExtFirmwareUpgradeStartRequest, xppCommandExtFirmwareUpgradeStartResponse)
    xppFirmwareUpgradeStartRequest(XNADDR *xna, const unsigned char *dstMac, const char *firmwareBinPath);
    ~xppFirmwareUpgradeStartRequest();
    unsigned long len();
    void setCancelOngoing(bool cancel)
    {
        cancelOngoing = cancel;
    }
    HANDLE takeFileHandle()
    {
        HANDLE handle = this->file;
        this->file = NULL;
        return handle;
    }
    unsigned long getFileSize()
    {
        return this->fileSize;
    }

  protected:
    void writePayload(unsigned char *buf);

  private:
    HANDLE file;
    bool cancelOngoing;
    unsigned long fileSize;
    unsigned char shaHash[20];
};

class xppFirmwareUpgradeStartResponse : public xppCommand
{
  public:
    OPCODE(xppCommandExtFirmwareUpgradeStartResponse)
    xppFirmwareUpgradeStartResponse(const unsigned char *buf);
    unsigned long len()
    {
        return 1;
    }
    xppFirmwareUpgradeResult result() const
    {
        return this->resultCode;
    }

  protected:
    void writePayload(unsigned char *buf)
    {
    }

  private:
    xppFirmwareUpgradeResult resultCode;
};

class xppFirmwareUpgradeChunkRequest : public xppCommand
{
  public:
    OPCODE_R(xppCommandExtFirmwareUpgradeChunkRequest, xppCommandExtFirmwareUpgradeChunkResponse)
    xppFirmwareUpgradeChunkRequest(XNADDR *xna, const unsigned char *dstMac, HANDLE f);
    ~xppFirmwareUpgradeChunkRequest();
    unsigned long len();
    const unsigned short getSentBytes()
    {
        return this->size;
    }

  protected:
    void writePayload(unsigned char *buf);

  private:
    unsigned long offset;
    unsigned char *data;
    unsigned short size;
    unsigned char shaHash[20];
};

class xppFirmwareUpgradeChunkResponse : public xppCommand
{
  public:
    OPCODE(xppCommandExtFirmwareUpgradeChunkResponse)
    xppFirmwareUpgradeChunkResponse(const unsigned char *buf);
    unsigned long len()
    {
        return 1;
    }
    xppFirmwareUpgradeResult result() const
    {
        return this->resultCode;
    }

  protected:
    void writePayload(unsigned char *buf)
    {
    }

  private:
    xppFirmwareUpgradeResult resultCode;
};

class xppFirmwareUpgradeCommitRequest : public xppCommand
{
  public:
    OPCODE_R(xppCommandExtFirmwareUpgradeCommitRequest, xppCommandExtFirmwareUpgradeCommitResponse)
    xppFirmwareUpgradeCommitRequest(XNADDR *xna, const unsigned char *dstMac) : xppCommand(xna, dstMac) {};
    unsigned long len()
    {
        return 0;
    }

  protected:
    void writePayload(unsigned char *buf)
    {
    }
};

class xppFirmwareUpgradeCommitResponse : public xppCommand
{
  public:
    OPCODE(xppCommandExtFirmwareUpgradeCommitResponse)
    xppFirmwareUpgradeCommitResponse(const unsigned char *buf);
    xppFirmwareUpgradeResult result() const
    {
        return this->resultCode;
    }
    unsigned long len()
    {
        return 1;
    }

  protected:
    void writePayload(unsigned char *buf)
    {
    }

  private:
    xppFirmwareUpgradeResult resultCode;
};