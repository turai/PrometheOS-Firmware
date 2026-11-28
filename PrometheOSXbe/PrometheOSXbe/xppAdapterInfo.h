#pragma once

#include "xppBeacon.h"
#include "xppCommand.h"
#include "xppHandshake.h"
#include <xtl.h>

enum xppAdapterInfoType
{
    tIpAddress = 0x01,
    tConnectionState = 0x02,
    tAdminPassword = 0x03,
    tNetworkMode = 0x04,
    tRadioChannel = 0x05,
    tBssid = 0x06,
    tSsid = 0x07,
    tAuthType = 0x08,
    tEncTypeEcho = 0x09,
    tWepKeySlot0 = 0x0a,
    tWepKeySlot1 = 0x0b,
    tWepKeySlot2 = 0x0c,
    tWepKeySlot3 = 0x0d,
    tCurrentChannel = 0x0e,
    tWep128Key = 0x0f,
    tWpaPmk = 0x10,
    tRadioState = 0x11,
    tAdapterMac = 0x81,
    tRegulatoryDomain = 0x82,
    tNetResetParam = 0x83,
    tChannel = 0x84,
    tTxRateCode = 0x85,
    tEepromBlock0 = 0x86,
    tEepromBlock1 = 0x87,
    tEepromBlock2 = 0x88,
    tEepromBlock3 = 0x89,
};

class xppAdapterInfoTLV
{
  public:
    virtual const xppAdapterInfoType type() = 0;
    unsigned long write(unsigned char *buf);
    virtual unsigned long minLen() = 0;
    virtual unsigned long maxLen() = 0;
    virtual unsigned long len()
    {
        return this->maxLen();
    }

  protected:
    unsigned long read(const unsigned char *buf);
    virtual unsigned char *data() = 0;
};

class xppAdapterInfoTLVIpAddress : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVIpAddress *read(const unsigned char *buf, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVIpAddress();
    const xppAdapterInfoType type()
    {
        return tIpAddress;
    }
    unsigned long minLen()
    {
        return 4;
    }
    unsigned long maxLen()
    {
        return 4;
    }
    const struct in_addr *getIpAddress() const
    {
        return &this->ipAddress;
    }

  protected:
    unsigned char *data();

  private:
    struct in_addr ipAddress;
};

class xppAdapterInfoTLVConnectionState : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVConnectionState *read(const unsigned char *buf, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVConnectionState();
    const xppAdapterInfoType type()
    {
        return tConnectionState;
    }
    unsigned long minLen()
    {
        return 1;
    }
    unsigned long maxLen()
    {
        return 1;
    }
    const DHCPState getConnectionState() const
    {
        return this->dhcpState;
    }

  protected:
    unsigned char *data();

  private:
    DHCPState dhcpState;
};

class xppAdapterInfoTLVAdminPassword : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVAdminPassword *read(const unsigned char *, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVAdminPassword();
    const xppAdapterInfoType type()
    {
        return tAdminPassword;
    }
    unsigned long minLen()
    {
        return 1;
    }
    unsigned long maxLen()
    {
        return 16;
    }
    unsigned long len()
    {
        return strnlen(this->adminPassword, 16);
    }
    const char *getAdminPassword() const
    {
        return this->adminPassword;
    }

  protected:
    unsigned char *data();

  private:
    char adminPassword[16];
};

class xppAdapterInfoTLVNetworkMode : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVNetworkMode *read(const unsigned char *, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVNetworkMode();
    const xppAdapterInfoType type()
    {
        return tNetworkMode;
    }
    unsigned long minLen()
    {
        return 1;
    }
    unsigned long maxLen()
    {
        return 1;
    }
    const bool getNetworkMode() const
    {
        return this->mode;
    }

  protected:
    unsigned char *data();

  private:
    bool mode;
};

class xppAdapterInfoTLVRadioChannel : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVRadioChannel *read(const unsigned char *, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVRadioChannel();
    const xppAdapterInfoType type()
    {
        return tRadioChannel;
    }
    unsigned long minLen()
    {
        return 1;
    }
    unsigned long maxLen()
    {
        return 1;
    }
    const unsigned char getRadioChannel() const
    {
        return this->channel;
    }

  protected:
    unsigned char *data();

  private:
    unsigned char channel;
};

class xppAdapterInfoTLVBSSID : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVBSSID *read(const unsigned char *, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVBSSID();
    const xppAdapterInfoType type()
    {
        return tBssid;
    }
    unsigned long minLen()
    {
        return 6;
    }
    unsigned long maxLen()
    {
        return 6;
    }
    const unsigned char *getBSSID() const
    {
        return this->bssid;
    }

  protected:
    unsigned char *data();

  private:
    unsigned char bssid[6];
};

class xppAdapterInfoTLVSSID : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVSSID *read(const unsigned char *, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVSSID();
    const xppAdapterInfoType type()
    {
        return tSsid;
    }
    unsigned long minLen()
    {
        return 1;
    }
    unsigned long maxLen()
    {
        return 32;
    }
    unsigned long len()
    {
        return strnlen((const char *)this->ssid, 32);
    }
    const unsigned char *getSSID() const
    {
        return this->ssid;
    }

  protected:
    unsigned char *data();

  private:
    unsigned char ssid[32];
};

enum AuthType
{
    atOpenNetwork = 0x02,
    atWep = 0x04,
    atWpaInfrastructure = 0x10,
    atWpaOpen = 0x20,
};

class xppAdapterInfoTLVAuthType : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVAuthType *read(const unsigned char *, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVAuthType();
    const xppAdapterInfoType type()
    {
        return tAuthType;
    }
    unsigned long minLen()
    {
        return 1;
    }
    unsigned long maxLen()
    {
        return 1;
    }
    const AuthType getAuthType() const
    {
        return this->authType;
    }

  protected:
    unsigned char *data();

  private:
    AuthType authType;
};

class xppAdapterInfoTLVEncTypeEcho : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVEncTypeEcho *read(const unsigned char *, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVEncTypeEcho();
    const xppAdapterInfoType type()
    {
        return tEncTypeEcho;
    }
    unsigned long minLen()
    {
        return 1;
    }
    unsigned long maxLen()
    {
        return 1;
    }
    const CipherCapability getEncType() const
    {
        return this->encType;
    }

  protected:
    unsigned char *data();

  private:
    CipherCapability encType;
};

class xppAdapterInfoTLVCurrentChannel : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVCurrentChannel *read(const unsigned char *, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVCurrentChannel();
    const xppAdapterInfoType type()
    {
        return tCurrentChannel;
    }
    unsigned long minLen()
    {
        return 1;
    }
    unsigned long maxLen()
    {
        return 1;
    }
    const unsigned char getCurrentChannel() const
    {
        return this->currentChannel;
    }

  protected:
    unsigned char *data();

  private:
    unsigned char currentChannel;
};

enum RadioState
{
    rsIdle = 0x01,
    rsAssociated = 0x02,
};

class xppAdapterInfoTLVRadioState : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVRadioState *read(const unsigned char *, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVRadioState();
    const xppAdapterInfoType type()
    {
        return tRadioState;
    }
    unsigned long minLen()
    {
        return 1;
    }
    unsigned long maxLen()
    {
        return 1;
    }
    const RadioState getRadioState() const
    {
        return this->radioState;
    }

  protected:
    unsigned char *data();

  private:
    RadioState radioState;
};

class xppAdapterInfoTLVAdapterMAC : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVAdapterMAC *read(const unsigned char *, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVAdapterMAC();
    const xppAdapterInfoType type()
    {
        return tAdapterMac;
    }
    unsigned long minLen()
    {
        return 6;
    }
    unsigned long maxLen()
    {
        return 6;
    }
    const unsigned char *getAdapterMAC() const
    {
        return this->adapterMAC;
    }

  protected:
    unsigned char *data();

  private:
    unsigned char adapterMAC[6];
};

enum RegulatoryDomain
{
    rdNorthAmerica = 0x10,
    rdCanada = 0x20,
    rdEurope = 0x30,
    rdSpain = 0x31,
    rdFrance = 0x32,
    rdJapan = 0x40,
    rdJapanAll = 0x41,
    rdUnknown = 0x00,
};

class xppAdapterInfoTLVRegulatoryDomain : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVRegulatoryDomain *read(const unsigned char *, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVRegulatoryDomain();
    const xppAdapterInfoType type()
    {
        return tRegulatoryDomain;
    }
    unsigned long minLen()
    {
        return 1;
    }
    unsigned long maxLen()
    {
        return 1;
    }
    const RegulatoryDomain getRegulatoryDomain() const
    {
        return this->regulatoryDomain;
    }

  protected:
    unsigned char *data();

  private:
    RegulatoryDomain regulatoryDomain;
};

enum ReconnectMode
{
    rmUnknown0 = 0x00,
    rmUnknown1 = 0x01,
    rmUnknown2 = 0x02,
};

class xppAdapterInfoTLVReconnectMode : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVReconnectMode *read(const unsigned char *, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVReconnectMode();
    const xppAdapterInfoType type()
    {
        return tNetResetParam;
    }
    unsigned long minLen()
    {
        return 1;
    }
    unsigned long maxLen()
    {
        return 1;
    }
    const ReconnectMode getReconnectMode() const
    {
        return this->reconnectMode;
    }

  protected:
    unsigned char *data();

  private:
    ReconnectMode reconnectMode;
};

class xppAdapterInfoTLVChannel : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVChannel *read(const unsigned char *, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVChannel();
    const xppAdapterInfoType type()
    {
        return tChannel;
    }
    unsigned long minLen()
    {
        return 1;
    }
    unsigned long maxLen()
    {
        return 1;
    }
    const unsigned char getChannel() const
    {
        return this->channel;
    }

  protected:
    unsigned char *data();

  private:
    unsigned char channel;
};

class xppAdapterInfoTLVTXRateCode : xppAdapterInfoTLV
{
  public:
    static xppAdapterInfoTLVTXRateCode *read(const unsigned char *, unsigned long *nBytesConsumed);
    xppAdapterInfoTLVTXRateCode();
    const xppAdapterInfoType type()
    {
        return tTxRateCode;
    }
    unsigned long minLen()
    {
        return 1;
    }
    unsigned long maxLen()
    {
        return 1;
    }
    const TxRateCode getTxRateCode() const
    {
        return this->txRateCode;
    }

  protected:
    unsigned char *data();

  private:
    TxRateCode txRateCode;
};

class xppAdapterInfoRequest : public xppCommand
{
  public:
    OPCODE_R(xppCommandAdapterInfoRequest, xppCommandAdapterInfoResponse)
    xppAdapterInfoRequest(XNADDR *xna, const unsigned char *dstMac, xppAdapterInfoType *types, unsigned char numTypes);
    ~xppAdapterInfoRequest();
    unsigned long len();

  protected:
    void writePayload(unsigned char *buf);

  private:
    unsigned char numTlvs;
    xppAdapterInfoTLV *tlvs[16];
};

class xppAdapterInfoResponse : public xppCommand
{
  public:
    template <class T> const T *getTLV(xppAdapterInfoType type) const
    {
        for (unsigned char i = 0; i < this->numTlvs; i++)
        {
            if (this->tlvs[i]->type() == type)
            {
                return (const T *)this->tlvs[i];
            }
        }
        return NULL;
    }
    OPCODE(xppCommandAdapterInfoResponse)
    xppAdapterInfoResponse(const unsigned char *buf);
    ~xppAdapterInfoResponse();
    unsigned long len();

  protected:
    void writePayload(unsigned char *)
    {
    }

  private:
    unsigned char numTlvs;
    xppAdapterInfoTLV *tlvs[16];
};