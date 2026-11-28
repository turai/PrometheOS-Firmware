#pragma once

#include "xnet.h"
#include <xtl.h>

#define ASSERT(cond)                                                                                                   \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(cond))                                                                                                   \
        {                                                                                                              \
            __asm { int 3 }                                                                                              \
            ;                                                                                                          \
        }                                                                                                              \
    } while (0);

inline unsigned long strnlen(const char *str, unsigned long maxlen)
{
    const char *nulPos = (const char *)memchr(str, 0, maxlen);
    return nulPos ? (unsigned long)(nulPos - str) : maxlen;
}

inline unsigned long strnlen(const unsigned char *str, unsigned long maxlen)
{
    const unsigned char *nulPos = (const unsigned char *)memchr((const char *)str, 0, maxlen);
    return nulPos ? (unsigned long)(nulPos - str) : maxlen;
}

enum xppCommandOpcode
{
    xppCommandHandshakeRequest = 0x01,
    xppCommandHandshakeResponse = 0x02,
    xppCommandNetworkListRequest = 0x03,
    xppCommandNetworkListResponse = 0x04,
    xppCommandAdapterInfoRequest = 0x05,
    xppCommandAdapterInfoResponse = 0x06,
    xppCommandConnectRequest = 0x07,
    xppCommandConnectResponse = 0x08,
    xppCommandBeaconRequest = 0x09,
    xppCommandBeaconResponse = 0x0a,
    xppCommandExtFirmwareUpgradeStartRequest = 0xfe,
    xppCommandExtFirmwareUpgradeStartResponse = 0xfd,
    xppCommandExtFirmwareUpgradeChunkRequest = 0xfc,
    xppCommandExtFirmwareUpgradeChunkResponse = 0xfb,
    xppCommandExtFirmwareUpgradeCommitRequest = 0xfa,
    xppCommandExtFirmwareUpgradeCommitResponse = 0xf9,
    xppCommandExtRebootRequest = 0xf8,
    xppCommandExtRebootResponse = 0xf7,
    xppCommandExtResetRequest = 0xf6,
    xppCommandExtResetResponse = 0xf5,
    xppCommandExtSettingsRequest = 0xf4,
    xppCommandExtSettingsResponse = 0xf3,
    xppCommandExtUpdateSettingsRequest = 0xf2,
    xppCommandExtUpdateSettingsResponse = 0xf1,
};

#define OPCODE(op)                                                                                                     \
    static xppCommandOpcode Opcode()                                                                                   \
    {                                                                                                                  \
        return op;                                                                                                     \
    }                                                                                                                  \
    xppCommandOpcode opcode() const                                                                                    \
    {                                                                                                                  \
        return Opcode();                                                                                               \
    }

#define OPCODE_R(op, op_r)                                                                                             \
    OPCODE(op)                                                                                                         \
    xppCommandOpcode expectedRspOpcode() const                                                                         \
    {                                                                                                                  \
        return op_r;                                                                                                   \
    }

class xppCommand
{
  public:
    static const XPP_HEADER_LEN = 12;
    static xppCommand *readPacket(xppCommand *request, CEnetHdr *enetHdr, unsigned char *payload);
    template <class T> T *as()
    {
        if (this->opcode() == T::Opcode())
        {
            return static_cast<T *>(this);
        }
        return NULL;
    }
    template <class T> const T *as() const
    {
        if (this->opcode() == T::Opcode())
        {
            return static_cast<const T *>(this);
        }
        return NULL;
    }
    virtual ~xppCommand() {};
    virtual xppCommandOpcode opcode() const = 0;
    virtual xppCommandOpcode expectedRspOpcode() const
    {
        return (xppCommandOpcode)0xff;
    };
    virtual unsigned long len() = 0;
    const unsigned char *getSender() const
    {
        return this->sourceMac;
    }
    unsigned short getXid()
    {
        return this->xid;
    }
    void writePacket(CEnetHdr *enetHdr, unsigned char *payload);

  protected:
    static const AlignTo4(unsigned long num)
    {
        return (num + 3) & ~3;
    }
    explicit xppCommand(XNADDR *xna, const unsigned char *dstMac);
    xppCommand() {};
    virtual void writePayload(unsigned char *buf) = 0;
    unsigned short xid;
    unsigned char sourceMac[6];
    unsigned char destinationMac[6];

  private:
    static void calculateChecksum(unsigned char *fPayload, unsigned long len);
};