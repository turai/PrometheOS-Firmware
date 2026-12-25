#include "xppNetworkList.h"

xppNetworkListRequest::xppNetworkListRequest(XNADDR *xna, const unsigned char *dstMac) : xppCommand(xna, dstMac)
{
}

const int NUM_NETWORKS_OFFSET = 0;
const int NUM_NETWORKS_LEN = 1;
const int NETWORKS_OFFSET = NUM_NETWORKS_OFFSET + NUM_NETWORKS_LEN;

const int BSSID_OFFSET = 0;
const int BSSID_LEN = 6;
const int IS_INFRASTRUCTURE_OFFSET = BSSID_OFFSET + BSSID_LEN;
const int IS_INFRASTRUCTURE_LEN = 1;
const int SSID_LEN_OFFSET = IS_INFRASTRUCTURE_OFFSET + IS_INFRASTRUCTURE_LEN;
const int SSID_LEN_LEN = 1;
const int SSID_OFFSET = SSID_LEN_OFFSET + SSID_LEN_LEN;
const int SSID_LEN = 32;
const int PHY_MODE_OFFSET = SSID_OFFSET + SSID_LEN;
const int PHY_MODE_LEN = 1;
const int CHANNEL_OFFSET = PHY_MODE_OFFSET + PHY_MODE_LEN;
const int CHANNEL_LEN = 1;
const int SEC_CAPS_OFFSET = CHANNEL_OFFSET + CHANNEL_LEN;
const int SEC_CAPS_LEN = 1;
const int CIPHER_CAPS_OFFSET = SEC_CAPS_OFFSET + SEC_CAPS_LEN;
const int CIPHER_CAPS_LEN = 1;
const int SIGNAL_OFFSET = CIPHER_CAPS_OFFSET + CIPHER_CAPS_LEN;
const int SIGNAL_LEN = 1;
const int SUPPORTED_RATES_OFFSET = SIGNAL_OFFSET + SIGNAL_LEN;
const int SUPPORTED_RATES_LEN = 8;
const int WIRELESS_NETWORK_WIRE_LEN = SUPPORTED_RATES_OFFSET + SUPPORTED_RATES_LEN + 8;

xppNetworkListResponse::xppNetworkListResponse(const unsigned char *buf)
{
    this->numNetworks = min(16, *(unsigned char *)(buf + NUM_NETWORKS_OFFSET));
    buf += NETWORKS_OFFSET;
    for (char i = 0; i < this->numNetworks; i++)
    {
        WirelessNetwork *network = &this->networks[i];
        memcpy(network->bssid, buf + BSSID_OFFSET, BSSID_LEN);
        network->isInfrastructure = *(unsigned char *)(buf + IS_INFRASTRUCTURE_OFFSET) == 1;
        char ssidLen = *(unsigned char *)(buf + SSID_LEN_OFFSET);
        memcpy(network->ssid, buf + SSID_OFFSET, ssidLen);
        if (ssidLen < 32)
        {
            network->ssid[ssidLen] = 0x00;
        }
        network->phyMode = (PhyMode) * (unsigned char *)(buf + PHY_MODE_OFFSET);
        network->channel = *(unsigned char *)(buf + CHANNEL_OFFSET);
        network->securityStatus = (SecurityStatus) * (unsigned char *)(buf + SEC_CAPS_OFFSET);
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