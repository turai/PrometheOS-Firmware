#include "xppReset.h"

xppResetRequest::xppResetRequest(XNADDR *xna, const unsigned char *dstMac) : xppCommand(xna, dstMac)
{
}

xppResetResponse::xppResetResponse(const unsigned char *buf)
{
    this->success = *(unsigned char *)buf == 1;
}