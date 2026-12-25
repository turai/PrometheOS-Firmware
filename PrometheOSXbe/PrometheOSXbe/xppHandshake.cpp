// Without xppSecrets.h (README.md) the secrets are zeros, and XPP adapters are refused. Visual Studio 2003 has no __has_include and needs the file.
#ifdef __has_include
#if !__has_include("xppSecrets.h")
#define XPP_NO_SECRETS
#endif
#endif
#ifndef XPP_NO_SECRETS
#include "xppSecrets.h"
#endif
#include "xppHandshake.h"

extern "C"
{
    __declspec(dllimport) void __stdcall XcHMAC(unsigned char *key, unsigned long keyLen, unsigned char *data,
                                                unsigned long dataLen, unsigned char *dataAlt, unsigned long dataAltLen,
                                                unsigned char *macOut);
}

const int HMAC_KEY_LEN = 16;
const int HMAC_SALT_LEN = 117;
const int COMPAT_STRING_LEN = 84;

#ifdef XPP_NO_SECRETS
static const unsigned char XPP_SECRET_HMAC_KEY[HMAC_KEY_LEN] = {0};
static const unsigned char XPP_SECRET_HMAC_SALT[HMAC_SALT_LEN] = {0};
static const unsigned char XPP_SECRET_COPYRIGHT[COMPAT_STRING_LEN] = {0};
#endif

const unsigned char BROADCAST_MACADDR[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

xppHandshakeRequest::xppHandshakeRequest(XNADDR *xna) : xppCommand(xna, BROADCAST_MACADDR)
{
    XNetRandom((unsigned char *)this->challenge, 16);
}

void xppHandshakeRequest::writePayload(unsigned char *buf)
{
    memcpy(buf, this->challenge, 16);
}

unsigned long xppHandshakeRequest::len()
{
    return xppCommand::AlignTo4(16); // lets waste some cycles
}

unsigned char *xppHandshakeRequest::getChallenge()
{
    return this->challenge;
}

const int HMAC_OFFSET = 0;
const int HMAC_LEN = 20;
const int COMPAT_STRING_OFFSET = HMAC_OFFSET + HMAC_LEN;
const int ADAPTER_NAME_OFFSET = COMPAT_STRING_OFFSET + COMPAT_STRING_LEN;
const int ADAPTER_NAME_LEN = 32;
const int FIRMWARE_VERSION_OFFSET = ADAPTER_NAME_OFFSET + ADAPTER_NAME_LEN;
const int FIRMWARE_VERSION_LEN = 32;
const int BSSID_OFFSET = FIRMWARE_VERSION_OFFSET + FIRMWARE_VERSION_LEN;
const int BSSID_LEN = 6;
const int SEC_CAPS_OFFSET = BSSID_OFFSET + BSSID_LEN;
const int SEC_CAPS_LEN = 1;
const int CIPHER_CAPS_OFFSET = SEC_CAPS_OFFSET + SEC_CAPS_LEN;
const int CIPHER_CAPS_LEN = 1;
const int CHANNEL_ALLOWLIST_OFFSET = CIPHER_CAPS_OFFSET + CIPHER_CAPS_LEN;
const int CHANNEL_ALLOWLIST_LEN = 4;
const int CHANNEL_ALLOWLIST_EXT_OFFSET = CHANNEL_ALLOWLIST_OFFSET + CHANNEL_ALLOWLIST_LEN;
const int CHANNEL_ALLOWLIST_EXT_LEN = 28;
const int RADIO_MODE_CAPS_OFFSET = CHANNEL_ALLOWLIST_EXT_OFFSET + CHANNEL_ALLOWLIST_EXT_LEN;
const int RADIO_MODE_CAPS_LEN = 1;
const int DHCP_STATE_OFFSET = RADIO_MODE_CAPS_OFFSET + RADIO_MODE_CAPS_LEN;
const int DHCP_STATE_LEN = 1;
const int CURRENT_IPADDR_OFFSET = DHCP_STATE_OFFSET + DHCP_STATE_LEN;
const int CURRENT_IPADDR_LEN = 4;
const int RADIO_ACTIVE_OFFSET = CURRENT_IPADDR_OFFSET + CURRENT_IPADDR_LEN;
const int RADIO_ACTIVE_LEN = 1;
const int AUTH_STATUS_OFFSET = RADIO_ACTIVE_OFFSET + RADIO_ACTIVE_LEN;
const int AUTH_STATUS_LEN = 1;
const int RADIO_ACTIVE_FLAG_OFFSET = AUTH_STATUS_OFFSET + AUTH_STATUS_LEN;
const int RADIO_ACTIVE_FLAG_LEN = 1;
const int CURRENT_CHANNEL_OFFSET = RADIO_ACTIVE_FLAG_OFFSET + RADIO_ACTIVE_FLAG_LEN;
const int CURRENT_CHANNEL_LEN = 1;
const int AUTH_ALG_OFFSET = CURRENT_CHANNEL_OFFSET + CURRENT_CHANNEL_LEN;
const int AUTH_ALG_LEN = 1;
const int SSID_LEN_OFFSET = AUTH_ALG_OFFSET + AUTH_ALG_LEN;
const int SSID_LEN_LEN = 1;
const int SSID_OFFSET = SSID_LEN_OFFSET + SSID_LEN_LEN;
const int SSID_LEN = 32;
const int OPMODE_OFFSET = SSID_OFFSET + SSID_LEN;
const int OPMODE_LEN = 1;
const int LINK_STATE_OFFSET = OPMODE_OFFSET + OPMODE_LEN;
const int LINK_STATE_LEN = 1;

xppHandshakeResponse *xppHandshakeResponse::verifyThenParse(xppCommand *request, CEnetHdr *enetHdr,
                                                            const unsigned char *buf)
{
    xppHandshakeRequest *handshakeRequest = request->as<xppHandshakeRequest>();
    if (handshakeRequest == NULL)
    {
        return NULL;
    }
    if (memcmp(buf + COMPAT_STRING_OFFSET, XPP_SECRET_COPYRIGHT, COMPAT_STRING_LEN) != 0)
    {
        return NULL;
    }
    unsigned char receivedMac[20];
    memcpy(receivedMac, buf + HMAC_OFFSET, HMAC_LEN);
    unsigned char hmacData[16 + 6];
    memcpy(hmacData, handshakeRequest->getChallenge(), 16);
    memcpy(hmacData + 16, enetHdr->srcMac, 6);
    unsigned char expectedMac[20];
    XcHMAC((unsigned char *)XPP_SECRET_HMAC_KEY, HMAC_KEY_LEN, hmacData, 16 + 6, (unsigned char *)XPP_SECRET_HMAC_SALT,
           HMAC_SALT_LEN, expectedMac);
    if (memcmp(receivedMac, expectedMac, 20) != 0)
    {
        return NULL;
    }
    return new xppHandshakeResponse(buf);
}

xppHandshakeResponse::xppHandshakeResponse(const unsigned char *buf)
{
    memcpy(this->adapterName, buf + ADAPTER_NAME_OFFSET, ADAPTER_NAME_LEN);
    memcpy(this->firmwareVersion, buf + FIRMWARE_VERSION_OFFSET, FIRMWARE_VERSION_LEN);
    memcpy(this->bssid, buf + BSSID_OFFSET, BSSID_LEN);
    this->securityCapabilities = (SecurityCapability) * (unsigned char *)(buf + SEC_CAPS_OFFSET);
    this->cipherCapabilities = (CipherCapability) * (unsigned char *)(buf + CIPHER_CAPS_OFFSET);
    this->allowedChannels = ntohl(*(unsigned long *)(buf + CHANNEL_ALLOWLIST_OFFSET));
    memcpy(this->allowedChannelsExt, buf + CHANNEL_ALLOWLIST_EXT_OFFSET, CHANNEL_ALLOWLIST_EXT_LEN);
    this->radioModeCapabilities = (RadioModeCapability) * (unsigned char *)(buf + RADIO_MODE_CAPS_OFFSET);
    this->dhcpState = (DHCPState) * (unsigned char *)(buf + DHCP_STATE_OFFSET);
    memcpy(this->currentIpAddr, buf + CURRENT_IPADDR_OFFSET, CURRENT_IPADDR_LEN);
    this->radioActive = (bool)*(unsigned char *)(buf + RADIO_ACTIVE_OFFSET);
    this->authStatus = (AuthStatus) * (unsigned char *)(buf + AUTH_STATUS_OFFSET);
    this->radioActiveFlag = (bool)*(unsigned char *)(buf + RADIO_ACTIVE_FLAG_OFFSET);
    this->currentChannel = *(unsigned char *)(buf + CURRENT_CHANNEL_OFFSET);
    this->authAlgorithm = (AuthAlgorithm) * (unsigned char *)(buf + AUTH_ALG_OFFSET);
    unsigned char ssidLength = *(unsigned char *)(buf + SSID_LEN_OFFSET);
    if (ssidLength > SSID_LEN)
        ssidLength = SSID_LEN;
    memcpy(this->ssid, buf + SSID_OFFSET, ssidLength);
    memset(this->ssid + ssidLength, 0x00, 32 - ssidLength);
    this->operatingMode = (OperatingMode) * (unsigned char *)(buf + OPMODE_OFFSET);
    this->linkState = (LinkState) * (unsigned char *)(buf + LINK_STATE_OFFSET);
}

unsigned long xppHandshakeResponse::len()
{
    return xppCommand::AlignTo4(256);
}

void xppHandshakeResponse::setSSID(const unsigned char *ssid)
{
    unsigned char len = strnlen(ssid, 32);
    memset(this->ssid, 0x00, 32);
    memcpy(this->ssid, ssid, len);
}

void xppHandshakeResponse::setBSSID(const unsigned char *bssid)
{
    memcpy(this->bssid, bssid, 6);
}

void xppHandshakeResponse::setChannel(unsigned char channel)
{
    this->currentChannel = channel;
}

void xppHandshakeResponse::setOperatingMode(OperatingMode mode)
{
    this->operatingMode = mode;
}

void xppHandshakeResponse::setLinkState(LinkState state)
{
    this->linkState = state;
}