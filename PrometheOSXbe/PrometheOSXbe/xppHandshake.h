#pragma once

#include "xnet.h"
#include "xppCommand.h"

enum SecurityCapability
{
    scWpaTkip = 0x02,
    scWep64 = scWpaTkip,
    scWepOpen = scWpaTkip,
    scWpaCcmpAes = 0x04,
    scWep128 = scWpaCcmpAes,
    scWepShared = scWpaCcmpAes,
    scWpa1RsnCapable = 0x10,
    scWpa2EnterpriseCapable = 0x20
};

enum CipherCapability
{
    cNone = 0x01,
    cWep64 = 0x02,
    cWep128 = 0x04,
    cWpaCcmpAes = 0x08,
    cWpaTkip = 0x10,
    cWpa2CcmpAes = 0x20,
};

enum RadioModeCapability
{
    cap80211B = 0x01,
    cap80211A = 0x02,
    cap80211G = 0x04,
};

enum OperatingMode
{
    opWpaTkip = 0x02,
    opWpaCcmpAes = 0x04,
    opWpa1RsnCapable = 0x10,
    opWpa2EnterpriseCapable = 0x20,
};

enum AuthStatus
{
    asAuthenticated = 0x00,
    asAssociating = 0x01,
    asOpenOrIdle = 0x02,
    asWepAssocInProgress = 0x03,
};

enum AuthAlgorithm
{
    aaOpen = 0x00,
    aaSharedKey = 0x01,
    aaWpaEap = 0x02,
};

enum DHCPState
{
    dsNone = 0x00,
    dsPresent = 0x01,
    dsManual = 0x02,
};

enum LinkState
{
    lsUnknown = 0x00,
    lsNoLink = 0x01,
    lsInfrastructure = 0x02,
    lsAdHoc = 0x04,
};

class xppHandshakeResponse;
class xppHandshakeRequest : public xppCommand
{
  public:
    OPCODE_R(xppCommandHandshakeRequest, xppCommandHandshakeResponse)
    xppHandshakeRequest(XNADDR *xna);
    unsigned long len();
    unsigned char *getChallenge();

  protected:
    void writePayload(unsigned char *buf);

  private:
    unsigned char challenge[16];
};

class xppHandshakeResponse : public xppCommand
{
  public:
    OPCODE(xppCommandHandshakeResponse)
    static xppHandshakeResponse *verifyThenParse(xppCommand *request, CEnetHdr *enetHdr, const unsigned char *buf);
    xppHandshakeResponse(const unsigned char *buf);
    unsigned long len();

    void setSSID(const unsigned char *ssid);
    void setBSSID(const unsigned char *bssid);
    void setChannel(unsigned char channel);
    void setOperatingMode(OperatingMode mode);
    void setLinkState(LinkState state);

    const AuthStatus getAuthStatus() const
    {
        return this->authStatus;
    }
    const unsigned char *getSsid() const
    {
        return this->ssid;
    }
    const unsigned char *getAdapterName() const
    {
        return this->adapterName;
    }
    const unsigned char *getFirmwareVersion() const
    {
        return this->firmwareVersion;
    }

  protected:
    void writePayload(unsigned char *)
    {
    }

  private:
    unsigned char adapterName[32];
    unsigned char firmwareVersion[32];
    unsigned char bssid[6];
    SecurityCapability securityCapabilities;
    CipherCapability cipherCapabilities;
    unsigned long allowedChannels;
    char allowedChannelsExt[28];
    RadioModeCapability radioModeCapabilities;
    DHCPState dhcpState;
    unsigned char currentIpAddr[4];
    bool radioActive;
    AuthStatus authStatus;
    bool radioActiveFlag;
    unsigned char currentChannel;
    AuthAlgorithm authAlgorithm;
    unsigned char ssid[32];
    OperatingMode operatingMode;
    LinkState linkState;
};