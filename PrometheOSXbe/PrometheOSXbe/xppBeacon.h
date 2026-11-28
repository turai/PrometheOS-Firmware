#pragma once

#include "xppCommand.h"
#include "xppHandshake.h"

enum TxRateCode
{
    none = 0x00,
    mbps1 = 0x02,
    mbps2 = 0x04,
    mbps5_5 = 0x0B,
    mbps11 = 0x16,
    mbps6 = 0x0C,
    mbps9 = 0x12,
    mbps12 = 0x18,
    mbps18 = 0x24,
    mbps24 = 0x30,
    mbps36 = 0x48,
    mbps48 = 0x60,
    mbps54 = 0x6C,
};

class xppBeaconRequest : public xppCommand
{
  public:
    OPCODE_R(xppCommandBeaconRequest, xppCommandBeaconResponse)
    xppBeaconRequest(XNADDR *xna, const unsigned char *dstMac);
    unsigned long len()
    {
        return 0;
    };

  protected:
    void writePayload(unsigned char *) {};
};

class xppBeaconResponse : public xppCommand
{
  public:
    OPCODE(xppCommandBeaconResponse)
    xppBeaconResponse(const unsigned char *buf);
    unsigned long len();

    const char getSmoothedRssi() const
    {
        return this->smoothedRssi;
    }
    const AuthStatus getAuthStatus() const
    {
        return this->authStatus;
    }

  protected:
    void writePayload(unsigned char *)
    {
    }

  private:
    AuthStatus authStatus;
    char smoothedRssi;
    TxRateCode txRate;
};