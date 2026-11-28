#pragma once

#include "xppCommand.h"
#include "xppHandshake.h"

enum xppConnectType
{
    ctSaveReboot = 0x00,
    ctIpAddress = 0x01,
    ctConnectionState = 0x02,
    ctAdminPassword = 0x03,
    ctOperatingMode = 0x04,
    ctChannel = 0x05,
    ctBssid = 0x06,
    ctSsid = 0x07,
    ctWpaAuthenc = 0x08,
    ctInitialEncType = 0x09,
    ctWepKeySlot0 = 0x0a,
    ctWepKeySlot1 = 0x0b,
    ctWepKeySlot2 = 0x0c,
    ctWepKeySlot3 = 0x0d,
    ctRadioChannel = 0x0e,
    ctWep128Key = 0x0f,
    ctWpaPmk = 0x10,
    ctAuthMode = 0x11,
    ctWpaKey = 0x12,
};

class xppConnectTLV
{
  public:
    virtual const xppConnectType type() = 0;
    unsigned long write(unsigned char *buf);
    virtual unsigned long minLen() = 0;
    virtual unsigned long maxLen() = 0;
    virtual unsigned long len();

  protected:
    virtual unsigned char *data() = 0;
};

#define CONN_TLV(name, minL, maxL)                                                                                     \
  public:                                                                                                              \
    static xppConnectTLV##name *read(const unsigned char *buf, unsigned long *nBytesConsumed);                         \
    const xppConnectType type()                                                                                        \
    {                                                                                                                  \
        return ct##name;                                                                                               \
    }                                                                                                                  \
    unsigned long minLen()                                                                                             \
    {                                                                                                                  \
        return minL;                                                                                                   \
    }                                                                                                                  \
    unsigned long maxLen()                                                                                             \
    {                                                                                                                  \
        return maxL;                                                                                                   \
    }                                                                                                                  \
                                                                                                                       \
  protected:                                                                                                           \
    unsigned char *data();

class xppConnectTLVSaveReboot : xppConnectTLV
{
    CONN_TLV(SaveReboot, 0, 0)
};

class xppConnectTLVIpAddress : xppConnectTLV
{
    CONN_TLV(IpAddress, 4, 4)
  public:
    void setIpAddress(const struct in_addr *ipAddress);

  private:
    struct in_addr ipAddress;
};

class xppConnectTLVConnectionState : xppConnectTLV
{
    CONN_TLV(ConnectionState, 1, 1)
  public:
    void setConnectionState(DHCPState dhcpState);

  private:
    DHCPState dhcpState;
};

class xppConnectTLVAdminPassword : xppConnectTLV
{
    CONN_TLV(AdminPassword, 1, 16)
  public:
    xppConnectTLVAdminPassword();
    unsigned long len();
    void setAdminPassword(const char *adminPassword);

  private:
    char adminPassword[16];
};

enum ConnectMode
{
    comAdHoc = 0x00,
    comInfrastructure = 0x01,
};

class xppConnectTLVOperatingMode : xppConnectTLV
{
    CONN_TLV(OperatingMode, 1, 1)
  public:
    void setOperatingMode(ConnectMode operatingMode);
    ConnectMode getOperatingMode() const
    {
        return this->operatingMode;
    }

  private:
    ConnectMode operatingMode;
};

class xppConnectTLVChannel : xppConnectTLV
{
    CONN_TLV(Channel, 1, 1)
  public:
    void setChannel(char channel);
    char getChannel() const
    {
        return this->channel;
    }

  private:
    char channel;
};

class xppConnectTLVBssid : xppConnectTLV
{
    CONN_TLV(Bssid, 6, 6)
  public:
    void setBSSID(const unsigned char *bssid);
    const unsigned char *getBSSID() const
    {
        return (const unsigned char *)this->bssid;
    }

  private:
    char bssid[6];
};

class xppConnectTLVSsid : xppConnectTLV
{
    CONN_TLV(Ssid, 1, 32)
  public:
    xppConnectTLVSsid();
    unsigned long len();
    void setSSID(const unsigned char *ssid);
    const unsigned char *getSSID() const
    {
        return this->ssid;
    }

  private:
    unsigned char ssid[32];
};

enum WpaAuthEncoding
{
    waeOpen = 0x00,
    waeWpaInfra = 0x10,
    waeWpaAdHoc = 0x20,
};

class xppConnectTLVWpaAuthenc : xppConnectTLV
{
    CONN_TLV(WpaAuthenc, 1, 1)
  public:
    void setWpaAuthEncoding(WpaAuthEncoding wpaAuthEnc);

  private:
    WpaAuthEncoding wpaAuthEnc;
};

enum InitialEncodingType
{
    ietUnspecified = 0x00,
    ietOpen = 0x01,
    ietWep64 = 0x02,
    ietWep128 = 0x04,
};

class xppConnectTLVInitialEncType : xppConnectTLV
{
    CONN_TLV(InitialEncType, 1, 1)
  public:
    void setInitialEncodingType(InitialEncodingType encodingType);

  private:
    InitialEncodingType initialEncodingType;
};

class xppConnectTLVWepKeySlot0 : xppConnectTLV
{
    CONN_TLV(WepKeySlot0, 5, 5)
  public:
    void setKey(const unsigned char *key);

  private:
    unsigned char wepKeySlot[5];
};

class xppConnectTLVWepKeySlot1 : xppConnectTLV
{
    CONN_TLV(WepKeySlot1, 5, 5)
  public:
    void setKey(const unsigned char *key);

  private:
    unsigned char wepKeySlot[5];
};

class xppConnectTLVWepKeySlot2 : xppConnectTLV
{
    CONN_TLV(WepKeySlot2, 5, 5)
  public:
    void setKey(const unsigned char *key);

  private:
    unsigned char wepKeySlot[5];
};

class xppConnectTLVWepKeySlot3 : xppConnectTLV
{
    CONN_TLV(WepKeySlot3, 5, 5)
  public:
    void setKey(const unsigned char *key);

  private:
    unsigned char wepKeySlot[5];
};

class xppConnectTLVRadioChannel : xppConnectTLV
{
    CONN_TLV(RadioChannel, 1, 1)
  public:
    void setRadioChannel(char radioChannel);

  private:
    char radioChannel;
};

class xppConnectTLVWep128Key : xppConnectTLV
{
    CONN_TLV(Wep128Key, 13, 13)
  public:
    void setKey(const unsigned char *key);

  private:
    unsigned char wep128Key[13];
};

class xppConnectTLVWpaPmk : xppConnectTLV
{
    CONN_TLV(WpaPmk, 32, 32)
  public:
    xppConnectTLVWpaPmk();
    void setPmk(const unsigned char *pmk);

  private:
    char wpaPmk[32];
};

class xppConnectTLVAuthMode : xppConnectTLV
{
    CONN_TLV(AuthMode, 1, 1)
  public:
    void setAuthMode(SecurityCapability authMode);

  private:
    SecurityCapability authMode;
};

class xppConnectTLVWpaKey : xppConnectTLV
{
    CONN_TLV(WpaKey, 8, 63)
  public:
    xppConnectTLVWpaKey();
    unsigned long len();
    void setKey(const unsigned char *key);

  private:
    unsigned char wpaKey[63];
};

class xppConnectRequest : public xppCommand
{
  public:
    OPCODE_R(xppCommandConnectRequest, xppCommandConnectResponse)
    xppConnectRequest(XNADDR *xna, const unsigned char *dstMac);
    ~xppConnectRequest();
    void addTLV(xppConnectTLV *tlv);
    xppConnectTLV *getTLVByType(xppConnectType type);
    unsigned long len();

  protected:
    void writePayload(unsigned char *buf);

  private:
    unsigned char numTlvs;
    xppConnectTLV *tlvs[16];
};

enum ConnectResponse
{
    creSuccess = 0x00,
    creRejected = 0x01,
    creRetry = 0x02,
    creRejected2 = 0x03,
    creError = 0x04,
    creTimeout = 0x05,
};

class xppConnectResponse : public xppCommand
{
  public:
    OPCODE(xppCommandConnectResponse)
    xppConnectResponse(const unsigned char *buf);
    unsigned long len();
    const ConnectResponse getResponse() const;

  protected:
    void writePayload(unsigned char *buf);

  private:
    ConnectResponse response;
};
