#include "xppNetworkList.h"

xppNetworkListRequest::xppNetworkListRequest(XNADDR *xna, const unsigned char *dstMac) : xppCommand(xna, dstMac)
{
}

const NUM_NETWORKS_OFFSET = 0;
const NUM_NETWORKS_LEN = 1;
const NETWORKS_OFFSET = NUM_NETWORKS_OFFSET + NUM_NETWORKS_LEN;

const BSSID_OFFSET = 0;
const BSSID_LEN = 6;
const HAS_AUTHENTICATION_OFFSET = BSSID_OFFSET + BSSID_LEN;
const HAS_AUTHENTICATION_LEN = 1;
const SSID_LEN_OFFSET = HAS_AUTHENTICATION_OFFSET + HAS_AUTHENTICATION_LEN;
const SSID_LEN_LEN = 1;
const SSID_OFFSET = SSID_LEN_OFFSET + SSID_LEN_LEN;
const SSID_LEN = 32;
const PHY_MODE_OFFSET = SSID_OFFSET + SSID_LEN;
const PHY_MODE_LEN = 1;
const CHANNEL_OFFSET = PHY_MODE_OFFSET + PHY_MODE_LEN;
const CHANNEL_LEN = 1;
const SEC_CAPS_OFFSET = CHANNEL_OFFSET + CHANNEL_LEN;
const SEC_CAPS_LEN = 1;
const CIPHER_CAPS_OFFSET = SEC_CAPS_OFFSET + SEC_CAPS_LEN;
const CIPHER_CAPS_LEN = 1;
const SIGNAL_OFFSET = CIPHER_CAPS_OFFSET + CIPHER_CAPS_LEN;
const SIGNAL_LEN = 1;
const SUPPORTED_RATES_OFFSET = SIGNAL_OFFSET + SIGNAL_LEN;
const SUPPORTED_RATES_LEN = 8;
const WIRELESS_NETWORK_WIRE_LEN = SUPPORTED_RATES_OFFSET + SUPPORTED_RATES_LEN + 8;

xppNetworkListResponse::xppNetworkListResponse(const unsigned char *buf)
{
    this->numNetworks = min(16, *(unsigned char *)(buf + NUM_NETWORKS_OFFSET));
    buf += NETWORKS_OFFSET;
    for (char i = 0; i < this->numNetworks; i++)
    {
        WirelessNetwork *network = &this->networks[i];
        memcpy(network->bssid, buf + BSSID_OFFSET, BSSID_LEN);
        network->hasAuthentication = *(unsigned char *)(buf + HAS_AUTHENTICATION_OFFSET) == 1;
        char ssidLen = *(unsigned char *)(buf + SSID_LEN_OFFSET);
        memcpy(network->ssid, buf + SSID_OFFSET, ssidLen);
        if (ssidLen < 32)
        {
            network->ssid[ssidLen] = 0x00;
        }
        network->phyMode = (PhyMode) * (unsigned char *)(buf + PHY_MODE_OFFSET);
        network->channel = *(unsigned char *)(buf + CHANNEL_OFFSET);
        network->securityCapabilities = (SecurityCapability) * (unsigned char *)(buf + SEC_CAPS_OFFSET);
        network->cipherCapabilities = (CipherCapability) * (unsigned char *)(buf + CIPHER_CAPS_OFFSET);
        network->signal = *(unsigned char *)(buf + SIGNAL_OFFSET);
        memcpy(network->supportedRates, buf + SUPPORTED_RATES_OFFSET, SUPPORTED_RATES_LEN);
        buf += WIRELESS_NETWORK_WIRE_LEN;
    }
}

unsigned long xppNetworkListResponse::len()
{
    return xppCommand::AlignTo4(1 + this->numNetworks * WIRELESS_NETWORK_WIRE_LEN);
}