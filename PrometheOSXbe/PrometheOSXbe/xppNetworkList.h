#pragma once

#include "xppBeacon.h"
#include "xppCommand.h"
#include "xppHandshake.h"

class xppNetworkListRequest : public xppCommand
{
  public:
    OPCODE_R(xppCommandNetworkListRequest, xppCommandNetworkListResponse)
    xppNetworkListRequest(XNADDR *xna, const unsigned char *dstMac);
    unsigned long len()
    {
        return 0;
    };

  protected:
    void writePayload(unsigned char *)
    {
    }
};

enum PhyMode
{
    a = 0x00,
    b = 0x01,
    g = 0x02,
};

struct WirelessNetwork
{
    unsigned char bssid[6];
    bool hasAuthentication;
    unsigned char ssid[32];
    PhyMode phyMode;
    unsigned char channel;
    SecurityCapability securityCapabilities;
    CipherCapability cipherCapabilities;
    unsigned char signal;
    char supportedRates[8];
};

class xppNetworkListResponse : public xppCommand
{
  public:
    OPCODE(xppCommandNetworkListResponse)
    xppNetworkListResponse(const unsigned char *buf);
    unsigned long len();

    unsigned const char getNumNetworks() const
    {
        return this->numNetworks;
    }
    const WirelessNetwork *getNetwork(char i) const
    {
        return &this->networks[i];
    }

  protected:
    void writePayload(unsigned char *)
    {
    }

  private:
    void readNetwork(const unsigned char *buf, WirelessNetwork *network);

    unsigned char numNetworks;
    WirelessNetwork networks[16];
};
