#include "xppConnect.h"

unsigned long xppConnectTLV::write(unsigned char *buf)
{
    unsigned long len = this->len();
    *buf = (unsigned char)this->type();
    *(buf + 1) = (unsigned char)len;
    memcpy(buf + 2, this->data(), len);
    return 2 + len;
}

unsigned long xppConnectTLV::len()
{
    return this->maxLen();
}

unsigned char *xppConnectTLVSaveReboot::data()
{
    return NULL;
}

unsigned char *xppConnectTLVIpAddress::data()
{
    return (unsigned char *)&this->ipAddress;
}

void xppConnectTLVIpAddress::setIpAddress(const struct in_addr *ipAddress)
{
    memcpy(&this->ipAddress, ipAddress, 4);
}

unsigned char *xppConnectTLVConnectionState::data()
{
    return (unsigned char *)&this->dhcpState;
}

void xppConnectTLVConnectionState::setConnectionState(DHCPState dhcpState)
{
    this->dhcpState = dhcpState;
}

xppConnectTLVAdminPassword::xppConnectTLVAdminPassword()
{
    memset(this->adminPassword, 0x00, sizeof(this->adminPassword));
}

unsigned char *xppConnectTLVAdminPassword::data()
{
    return (unsigned char *)this->adminPassword;
}

unsigned long xppConnectTLVAdminPassword::len()
{
    return strnlen((const char *)this->adminPassword, 16);
}

void xppConnectTLVAdminPassword::setAdminPassword(const char *adminPassword)
{
    memset(this->adminPassword, 0x00, sizeof(this->adminPassword));
    unsigned long len = strnlen(adminPassword, 16);
    memcpy(this->adminPassword, adminPassword, len);
}

unsigned char *xppConnectTLVOperatingMode::data()
{
    return (unsigned char *)&this->operatingMode;
}

void xppConnectTLVOperatingMode::setOperatingMode(ConnectMode operatingMode)
{
    this->operatingMode = operatingMode;
}

unsigned char *xppConnectTLVChannel::data()
{
    return (unsigned char *)&this->channel;
}

void xppConnectTLVChannel::setChannel(char channel)
{
    this->channel = channel;
}

unsigned char *xppConnectTLVBssid::data()
{
    return (unsigned char *)this->bssid;
}

void xppConnectTLVBssid::setBSSID(const unsigned char *bssid)
{
    memcpy(this->bssid, bssid, 6);
}

xppConnectTLVSsid::xppConnectTLVSsid()
{
    memset(this->ssid, 0x00, sizeof(this->ssid));
}

unsigned char *xppConnectTLVSsid::data()
{
    return this->ssid;
}

unsigned long xppConnectTLVSsid::len()
{
    return strnlen((const char *)this->ssid, 32);
}

void xppConnectTLVSsid::setSSID(const unsigned char *ssid)
{
    memset(this->ssid, 0x00, sizeof(this->ssid));
    unsigned long len = strnlen(ssid, 32);
    memcpy(this->ssid, ssid, len);
}

unsigned char *xppConnectTLVWpaAuthenc::data()
{
    return (unsigned char *)&this->wpaAuthEnc;
}

void xppConnectTLVWpaAuthenc::setWpaAuthEncoding(WpaAuthEncoding wpaAuthEnc)
{
    this->wpaAuthEnc = wpaAuthEnc;
}

unsigned char *xppConnectTLVInitialEncType::data()
{
    return (unsigned char *)&this->initialEncodingType;
}

void xppConnectTLVInitialEncType::setInitialEncodingType(InitialEncodingType encodingType)
{
    this->initialEncodingType = encodingType;
}

unsigned char *xppConnectTLVWepKeySlot0::data()
{
    return this->wepKeySlot;
}

void xppConnectTLVWepKeySlot0::setKey(const unsigned char *key)
{
    memcpy(this->wepKeySlot, key, 5);
}

unsigned char *xppConnectTLVWepKeySlot1::data()
{
    return this->wepKeySlot;
}

void xppConnectTLVWepKeySlot1::setKey(const unsigned char *key)
{
    memcpy(this->wepKeySlot, key, 5);
}

unsigned char *xppConnectTLVWepKeySlot2::data()
{
    return this->wepKeySlot;
}

void xppConnectTLVWepKeySlot2::setKey(const unsigned char *key)
{
    memcpy(this->wepKeySlot, key, 5);
}

unsigned char *xppConnectTLVWepKeySlot3::data()
{
    return this->wepKeySlot;
}

void xppConnectTLVWepKeySlot3::setKey(const unsigned char *key)
{
    memcpy(this->wepKeySlot, key, 5);
}

unsigned char *xppConnectTLVRadioChannel::data()
{
    return (unsigned char *)&this->radioChannel;
}

void xppConnectTLVRadioChannel::setRadioChannel(char radioChannel)
{
    this->radioChannel = radioChannel;
}

unsigned char *xppConnectTLVWep128Key::data()
{
    return this->wep128Key;
}

void xppConnectTLVWep128Key::setKey(const unsigned char *key)
{
    memcpy(this->wep128Key, key, 13);
}

xppConnectTLVWpaPmk::xppConnectTLVWpaPmk()
{
    memset(this->wpaPmk, 0x00, sizeof(this->wpaPmk));
}

unsigned char *xppConnectTLVWpaPmk::data()
{
    return (unsigned char *)this->wpaPmk;
}

void xppConnectTLVWpaPmk::setPmk(const unsigned char *pmk)
{
    memset(this->wpaPmk, 0x00, sizeof(this->wpaPmk));
    unsigned long len = strnlen(pmk, 32);
    memcpy(this->wpaPmk, pmk, len);
}

unsigned char *xppConnectTLVAuthMode::data()
{
    return (unsigned char *)&this->authMode;
}

void xppConnectTLVAuthMode::setAuthMode(SecurityCapability authMode)
{
    this->authMode = authMode;
}

xppConnectTLVWpaKey::xppConnectTLVWpaKey()
{
    memset(this->wpaKey, 0x00, sizeof(this->wpaKey));
}

unsigned char *xppConnectTLVWpaKey::data()
{
    return this->wpaKey;
}

unsigned long xppConnectTLVWpaKey::len()
{
    return strnlen((const char *)this->wpaKey, 63);
}

void xppConnectTLVWpaKey::setKey(const unsigned char *key)
{
    unsigned long len = strnlen(key, 63);
    memcpy(this->wpaKey, key, len);
}

xppConnectRequest::xppConnectRequest(XNADDR *xna, const unsigned char *dstMac) : xppCommand(xna, dstMac)
{
    this->numTlvs = 0;
}

xppConnectRequest::~xppConnectRequest()
{
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        delete this->tlvs[i];
        this->tlvs[i] = NULL;
    }
}

void xppConnectRequest::addTLV(xppConnectTLV *tlv)
{
    if (this->numTlvs == 16)
    {
        delete tlv;
        return;
    }
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        if (this->tlvs[i]->type() == tlv->type())
        {
            delete this->tlvs[i];
            this->tlvs[i] = tlv;
            return;
        }
    }
    this->tlvs[this->numTlvs++] = tlv;
}

xppConnectTLV *xppConnectRequest::getTLVByType(xppConnectType type)
{
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        if (this->tlvs[i]->type() == type)
        {
            return this->tlvs[i];
        }
    }
    return NULL;
}

unsigned long xppConnectRequest::len()
{
    unsigned long len = 1;
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        len += this->tlvs[i]->len() + 2;
    }
    return xppCommand::AlignTo4(len);
}

void xppConnectRequest::writePayload(unsigned char *buf)
{
    *buf = this->numTlvs;
    unsigned char *tlvBuf = buf + 1;
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        xppConnectTLV *tlv = this->tlvs[i];
        tlvBuf += tlv->write(tlvBuf);
    }
}

xppConnectResponse::xppConnectResponse(const unsigned char *buf)
{
    this->response = (ConnectResponse)*buf;
}

unsigned long xppConnectResponse::len()
{
    return 1;
}

const ConnectResponse xppConnectResponse::getResponse() const
{
    return this->response;
}

void xppConnectResponse::writePayload(unsigned char *buf)
{
}