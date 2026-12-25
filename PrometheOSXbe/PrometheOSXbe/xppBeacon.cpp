#include "xppBeacon.h"

xppBeaconRequest::xppBeaconRequest(XNADDR *xna, const unsigned char *dstMac) : xppCommand(xna, dstMac)
{
}

const int AUTH_STATUS_OFFSET = 0;
const int AUTH_STATUS_LEN = 1;
const int SMOOTHED_RSSI_OFFSET = AUTH_STATUS_OFFSET + AUTH_STATUS_LEN;
const int SMOOTHED_RSSI_LEN = 1;
const int TX_RATE_CODE_OFFSET = SMOOTHED_RSSI_OFFSET + SMOOTHED_RSSI_LEN;
const int TX_RATE_CODE_LEN = 1;

xppBeaconResponse::xppBeaconResponse(const unsigned char *buf)
{
    this->authStatus = (AuthStatus) * (unsigned char *)(buf + AUTH_STATUS_OFFSET);
    this->smoothedRssi = *(char *)(buf + SMOOTHED_RSSI_OFFSET);
    this->txRate = (TxRateCode) * (unsigned char *)(buf + TX_RATE_CODE_OFFSET);
}

unsigned long xppBeaconResponse::len()
{
    return 4;
}