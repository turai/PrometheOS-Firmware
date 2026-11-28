#include "xppReboot.h"

xppRebootRequest::xppRebootRequest(XNADDR *xna, const unsigned char *dstMac) : xppCommand(xna, dstMac)
{
}

xppRebootResponse::xppRebootResponse(const unsigned char *buf)
{
    this->success = *(unsigned char *)buf == 1;
}