#include <xtl.h>

#include "utils.h"
#include "xppCommand.h"

#include "xppAdapterInfo.h"
#include "xppBeacon.h"
#include "xppConnect.h"
#include "xppFirmwareUpgrade.h"
#include "xppHandshake.h"
#include "xppNetworkList.h"
#include "xppReboot.h"
#include "xppReset.h"
#include "xppSettings.h"

xppCommand::xppCommand(XNADDR *xna, const unsigned char *dstMac)
{
    memcpy(this->sourceMac, xna->abEnet, 6);
    memcpy(this->destinationMac, dstMac, 6);
    XNetRandom((unsigned char *)&this->xid, sizeof(unsigned short));
}

const int XPP_ETHERTYPE = htons(0x886f);
const int XPP_MAGIC = *(unsigned long *)"XBOX";

const int XPP_MAGIC_OFFSET = 0;
const int XPP_VERSION_OFFSET = 4;
const int XPP_SUBVERSION_OFFSET = 5;
const int XPP_BODY_SIZE_OFFSET = 6;
const int XPP_COMMAND_OFFSET = 7;
const int XPP_XID_OFFSET = 8;
const int XPP_CHECKSUM_OFFSET = 10;
const int XPP_PAYLOAD_OFFSET = xppCommand::XPP_HEADER_LEN;

void xppCommand::writePacket(CEnetHdr *ethHeader, unsigned char *fPayload)
{
    memcpy(ethHeader->dstMac, this->destinationMac, 6);
    memcpy(ethHeader->srcMac, this->sourceMac, 6);
    ethHeader->etherType = XPP_ETHERTYPE;
    memcpy(fPayload + XPP_MAGIC_OFFSET, &XPP_MAGIC, sizeof(unsigned long));
    *(fPayload + XPP_VERSION_OFFSET) = 1;
    *(fPayload + XPP_SUBVERSION_OFFSET) = 1;
    *(fPayload + XPP_COMMAND_OFFSET) = this->opcode();
    unsigned short *packetXid = (unsigned short *)(fPayload + XPP_XID_OFFSET);
    *packetXid = htons(this->xid);
    unsigned char *payload = fPayload + XPP_PAYLOAD_OFFSET;
    this->writePayload(payload);
    unsigned char *packetBodyLen = (unsigned char *)(fPayload + XPP_BODY_SIZE_OFFSET);
    unsigned long payloadLen = this->len();
    *packetBodyLen = (unsigned char)((12 + payloadLen) / 4);
    this->calculateChecksum(fPayload, payloadLen + 12);
}

void xppCommand::calculateChecksum(unsigned char *fPayload, unsigned long len)
{
    unsigned short *checksum = (unsigned short *)(fPayload + XPP_CHECKSUM_OFFSET);
    *checksum = 0;
    unsigned long sum = 0;
    while (len >= 2)
    {
        sum += ((unsigned short)fPayload[0] << 8) | fPayload[1];
        fPayload += 2;
        len -= 2;
    }
    if (len != 0)
    {
        sum += (unsigned short)fPayload[0] << 8;
    }
    while (sum >> 16)
    {
        sum = (sum & 0xffff) + (sum >> 16);
    }
    sum = htons((unsigned short)~sum);
    *checksum = (unsigned short)sum;
}

xppCommand *xppCommand::readPacket(xppCommand *request, CEnetHdr *enetHdr, unsigned char *payload)
{
    if (enetHdr->etherType != XPP_ETHERTYPE)
    {
        utils::debugPrint("Ethertype is not XPP, failing\n");
        return NULL;
    }
    unsigned long magic = *(unsigned long *)(payload + XPP_MAGIC_OFFSET);
    if (magic != XPP_MAGIC)
    {
        utils::debugPrint("Invalid magic byte sequence, failing\n");
        return NULL;
    }
    xppCommandOpcode opcode = (xppCommandOpcode) * (payload + XPP_COMMAND_OFFSET);
    if (opcode != request->expectedRspOpcode())
    {
        utils::debugPrint("Response has an unexpected opcode: %d, expected: %d", opcode, request->expectedRspOpcode());
        return NULL;
    }
    unsigned short packetXid = *(unsigned short *)(payload + XPP_XID_OFFSET);
    unsigned short payloadLen = (unsigned short)*(unsigned char *)(payload + XPP_BODY_SIZE_OFFSET) * 4 + 12;
    unsigned short *pChecksum = (unsigned short *)(payload + XPP_CHECKSUM_OFFSET);
    unsigned short recvdChecksum = *pChecksum;
    calculateChecksum(payload, payloadLen);
    if (*pChecksum != recvdChecksum)
    {
        utils::debugPrint("Invalid checksum, failing\n");
        return NULL;
    }
    unsigned char *payloadBuf = payload + XPP_PAYLOAD_OFFSET;
    xppCommand *packet;
    switch (opcode)
    {
    case xppCommandHandshakeResponse:
        packet = xppHandshakeResponse::verifyThenParse(request, enetHdr, payloadBuf);
        break;
    case xppCommandNetworkListResponse:
        packet = new xppNetworkListResponse(payloadBuf);
        break;
    case xppCommandAdapterInfoResponse:
        packet = new xppAdapterInfoResponse(payloadBuf);
        break;
    case xppCommandConnectResponse:
        packet = new xppConnectResponse(payloadBuf);
        break;
    case xppCommandBeaconResponse:
        packet = new xppBeaconResponse(payloadBuf);
        break;
    case xppCommandExtFirmwareUpgradeStartResponse:
        packet = new xppFirmwareUpgradeStartResponse(payloadBuf);
        break;
    case xppCommandExtFirmwareUpgradeChunkResponse:
        packet = new xppFirmwareUpgradeChunkResponse(payloadBuf);
        break;
    case xppCommandExtFirmwareUpgradeCommitResponse:
        packet = new xppFirmwareUpgradeCommitResponse(payloadBuf);
        break;
    case xppCommandExtRebootResponse:
        packet = new xppRebootResponse(payloadBuf);
        break;
    case xppCommandExtResetResponse:
        packet = new xppResetResponse(payloadBuf);
        break;
    case xppCommandExtSettingsResponse:
        packet = new xppSettingsResponse(payloadBuf);
        break;
    case xppCommandExtUpdateSettingsResponse:
        packet = new xppSettingsUpdateResponse(payloadBuf);
        break;
    default:
        return NULL;
    }
    memcpy(packet->destinationMac, enetHdr->dstMac, 6);
    memcpy(packet->sourceMac, enetHdr->srcMac, 6);
    packet->xid = packetXid;
    return packet;
}
