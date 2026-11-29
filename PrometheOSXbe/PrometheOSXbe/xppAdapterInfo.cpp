#include "xppAdapterInfo.h"
#include "utils.h"

unsigned long xppAdapterInfoTLV::write(unsigned char *buf)
{
    *buf = (unsigned char)this->type();
    *(buf + 1) = (unsigned char)this->maxLen();
    return 2;
}

unsigned long xppAdapterInfoTLV::read(const unsigned char *buf)
{
    ASSERT((unsigned char)this->type() == *buf);
    unsigned char len = *(buf + 1);
    ASSERT(len >= this->minLen() && len <= this->maxLen());
    unsigned char *pData = this->data();
    memcpy(pData, buf + 2, len);
    return len + 2;
}

xppAdapterInfoTLVIpAddress::xppAdapterInfoTLVIpAddress() : xppAdapterInfoTLV()
{
    this->ipAddress.S_un.S_addr = 0;
}

xppAdapterInfoTLVIpAddress *xppAdapterInfoTLVIpAddress::read(const unsigned char *buf, unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVIpAddress *thiz = new xppAdapterInfoTLVIpAddress();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVIpAddress::data()
{
    return (unsigned char *)&this->ipAddress.S_un.S_addr;
}

xppAdapterInfoTLVConnectionState::xppAdapterInfoTLVConnectionState() : xppAdapterInfoTLV()
{
    this->dhcpState = dsNone;
}

xppAdapterInfoTLVConnectionState *xppAdapterInfoTLVConnectionState::read(const unsigned char *buf,
                                                                         unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVConnectionState *thiz = new xppAdapterInfoTLVConnectionState();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVConnectionState::data()
{
    return (unsigned char *)&this->dhcpState;
}

xppAdapterInfoTLVAdminPassword::xppAdapterInfoTLVAdminPassword() : xppAdapterInfoTLV()
{
    memset(this->adminPassword, 0x00, sizeof(this->adminPassword));
}

xppAdapterInfoTLVAdminPassword *xppAdapterInfoTLVAdminPassword::read(const unsigned char *buf,
                                                                     unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVAdminPassword *thiz = new xppAdapterInfoTLVAdminPassword();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVAdminPassword::data()
{
    return (unsigned char *)this->adminPassword;
}

xppAdapterInfoTLVNetworkMode::xppAdapterInfoTLVNetworkMode() : xppAdapterInfoTLV()
{
    this->mode = false;
}

xppAdapterInfoTLVNetworkMode *xppAdapterInfoTLVNetworkMode::read(const unsigned char *buf,
                                                                 unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVNetworkMode *thiz = new xppAdapterInfoTLVNetworkMode();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVNetworkMode::data()
{
    return (unsigned char *)&this->mode;
}

xppAdapterInfoTLVRadioChannel::xppAdapterInfoTLVRadioChannel() : xppAdapterInfoTLV()
{
    this->channel = 0;
}

xppAdapterInfoTLVRadioChannel *xppAdapterInfoTLVRadioChannel::read(const unsigned char *buf,
                                                                   unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVRadioChannel *thiz = new xppAdapterInfoTLVRadioChannel();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVRadioChannel::data()
{
    return (unsigned char *)&this->channel;
}

xppAdapterInfoTLVBSSID::xppAdapterInfoTLVBSSID() : xppAdapterInfoTLV()
{
    memset(this->bssid, 0x00, sizeof(this->bssid));
}

xppAdapterInfoTLVBSSID *xppAdapterInfoTLVBSSID::read(const unsigned char *buf, unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVBSSID *thiz = new xppAdapterInfoTLVBSSID();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVBSSID::data()
{
    return (unsigned char *)this->bssid;
}

xppAdapterInfoTLVSSID::xppAdapterInfoTLVSSID() : xppAdapterInfoTLV()
{
    memset(this->ssid, 0x00, sizeof(this->ssid));
}

xppAdapterInfoTLVSSID *xppAdapterInfoTLVSSID::read(const unsigned char *buf, unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVSSID *thiz = new xppAdapterInfoTLVSSID();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVSSID::data()
{
    return (unsigned char *)this->ssid;
}

xppAdapterInfoTLVAuthType::xppAdapterInfoTLVAuthType() : xppAdapterInfoTLV()
{
    this->authType = atOpenNetwork;
}
xppAdapterInfoTLVAuthType *xppAdapterInfoTLVAuthType::read(const unsigned char *buf, unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVAuthType *thiz = new xppAdapterInfoTLVAuthType();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVAuthType::data()
{
    return (unsigned char *)&this->authType;
}

xppAdapterInfoTLVEncTypeEcho::xppAdapterInfoTLVEncTypeEcho() : xppAdapterInfoTLV()
{
    this->encType = (CipherCapability)0;
}

xppAdapterInfoTLVEncTypeEcho *xppAdapterInfoTLVEncTypeEcho::read(const unsigned char *buf,
                                                                 unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVEncTypeEcho *thiz = new xppAdapterInfoTLVEncTypeEcho();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVEncTypeEcho::data()
{
    return (unsigned char *)&this->encType;
}

xppAdapterInfoTLVCurrentChannel::xppAdapterInfoTLVCurrentChannel() : xppAdapterInfoTLV()
{
    this->currentChannel = 0;
}

xppAdapterInfoTLVCurrentChannel *xppAdapterInfoTLVCurrentChannel::read(const unsigned char *buf,
                                                                       unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVCurrentChannel *thiz = new xppAdapterInfoTLVCurrentChannel();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVCurrentChannel::data()
{
    return (unsigned char *)&this->currentChannel;
}

xppAdapterInfoTLVRadioState::xppAdapterInfoTLVRadioState() : xppAdapterInfoTLV()
{
    this->radioState = rsIdle;
}

xppAdapterInfoTLVRadioState *xppAdapterInfoTLVRadioState::read(const unsigned char *buf, unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVRadioState *thiz = new xppAdapterInfoTLVRadioState();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVRadioState::data()
{
    return (unsigned char *)&this->radioState;
}

xppAdapterInfoTLVAdapterMAC::xppAdapterInfoTLVAdapterMAC() : xppAdapterInfoTLV()
{
    memset(this->adapterMAC, 0x00, sizeof(this->adapterMAC));
}

xppAdapterInfoTLVAdapterMAC *xppAdapterInfoTLVAdapterMAC::read(const unsigned char *buf, unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVAdapterMAC *thiz = new xppAdapterInfoTLVAdapterMAC();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVAdapterMAC::data()
{
    return (unsigned char *)this->adapterMAC;
}

xppAdapterInfoTLVRegulatoryDomain::xppAdapterInfoTLVRegulatoryDomain() : xppAdapterInfoTLV()
{
    this->regulatoryDomain = rdUnknown;
}

xppAdapterInfoTLVRegulatoryDomain *xppAdapterInfoTLVRegulatoryDomain::read(const unsigned char *buf,
                                                                           unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVRegulatoryDomain *thiz = new xppAdapterInfoTLVRegulatoryDomain();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVRegulatoryDomain::data()
{
    return (unsigned char *)&this->regulatoryDomain;
}

xppAdapterInfoTLVReconnectMode::xppAdapterInfoTLVReconnectMode() : xppAdapterInfoTLV()
{
    this->reconnectMode = rmUnknown0;
}

xppAdapterInfoTLVReconnectMode *xppAdapterInfoTLVReconnectMode::read(const unsigned char *buf,
                                                                     unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVReconnectMode *thiz = new xppAdapterInfoTLVReconnectMode();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVReconnectMode::data()
{
    return (unsigned char *)&this->reconnectMode;
}

xppAdapterInfoTLVChannel::xppAdapterInfoTLVChannel() : xppAdapterInfoTLV()
{
    this->channel = 0;
}

xppAdapterInfoTLVChannel *xppAdapterInfoTLVChannel::read(const unsigned char *buf, unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVChannel *thiz = new xppAdapterInfoTLVChannel();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVChannel::data()
{
    return (unsigned char *)&this->channel;
}

xppAdapterInfoTLVTXRateCode::xppAdapterInfoTLVTXRateCode() : xppAdapterInfoTLV()
{
    this->txRateCode = (TxRateCode)0;
}
xppAdapterInfoTLVTXRateCode *xppAdapterInfoTLVTXRateCode::read(const unsigned char *buf, unsigned long *nBytesConsumed)
{
    xppAdapterInfoTLVTXRateCode *thiz = new xppAdapterInfoTLVTXRateCode();
    *nBytesConsumed = thiz->xppAdapterInfoTLV::read(buf);
    return thiz;
}

unsigned char *xppAdapterInfoTLVTXRateCode::data()
{
    return (unsigned char *)&this->txRateCode;
}

xppAdapterInfoRequest::xppAdapterInfoRequest(XNADDR *xna, const unsigned char *dstMac, xppAdapterInfoType *types,
                                             unsigned char numTypes)
    : xppCommand(xna, dstMac)
{
    unsigned char idx = 0;
    for (unsigned char i = 0; i < numTypes; i++)
    {
        switch (types[i])
        {
        case tIpAddress:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVIpAddress();
            break;
        case tConnectionState:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVConnectionState();
            break;
        case tAdminPassword:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVAdminPassword();
            break;
        case tNetworkMode:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVNetworkMode();
            break;
        case tRadioChannel:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVRadioChannel();
            break;
        case tBssid:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVBSSID();
            break;
        case tSsid:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVSSID();
            break;
        case tAuthType:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVAuthType();
            break;
        case tEncTypeEcho:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVEncTypeEcho();
            break;
        case tCurrentChannel:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVCurrentChannel();
            break;
        case tRadioState:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVRadioState();
            break;
        case tAdapterMac:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVAdapterMAC();
            break;
        case tRegulatoryDomain:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVRegulatoryDomain();
            break;
        case tNetResetParam:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVReconnectMode();
            break;
        case tChannel:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVChannel();
            break;
        case tTxRateCode:
            tlvs[idx] = (xppAdapterInfoTLV *)new xppAdapterInfoTLVTXRateCode();
            break;
        default:
            continue;
        }
        idx++;
    }
    this->numTlvs = idx;
}

xppAdapterInfoRequest::~xppAdapterInfoRequest()
{
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        delete this->tlvs[i];
        this->tlvs[i] = NULL;
    }
}

unsigned long xppAdapterInfoRequest::len()
{
    unsigned long len = 1 + this->numTlvs * 2;
    return xppCommand::AlignTo4(len);
}

void xppAdapterInfoRequest::writePayload(unsigned char *buf)
{
    *buf = this->numTlvs;
    unsigned char *tlvBuf = buf + 1;
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        xppAdapterInfoTLV *tlv = this->tlvs[i];
        tlvBuf += tlv->write(tlvBuf);
    }
}

xppAdapterInfoResponse::xppAdapterInfoResponse(const unsigned char *buf)
{
    const char numTlvs = min(26, *(buf + 1));
    const unsigned char *tlvBuf = buf + 2;
    unsigned char idx = 0;
    unsigned long consumedBytes = 0;
    xppAdapterInfoType type;
    for (unsigned char i = 0; i < numTlvs; i++)
    {
        type = (xppAdapterInfoType)*tlvBuf;
        switch (type)
        {
        case tIpAddress:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVIpAddress::read(tlvBuf, &consumedBytes);
            break;
        case tConnectionState:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVConnectionState::read(tlvBuf, &consumedBytes);
            break;
        case tAdminPassword:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVAdminPassword::read(tlvBuf, &consumedBytes);
            break;
        case tNetworkMode:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVNetworkMode::read(tlvBuf, &consumedBytes);
            break;
        case tRadioChannel:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVRadioChannel::read(tlvBuf, &consumedBytes);
            break;
        case tBssid:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVBSSID::read(tlvBuf, &consumedBytes);
            break;
        case tSsid:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVSSID::read(tlvBuf, &consumedBytes);
            break;
        case tAuthType:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVAuthType::read(tlvBuf, &consumedBytes);
            break;
        case tEncTypeEcho:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVEncTypeEcho::read(tlvBuf, &consumedBytes);
            break;
        case tCurrentChannel:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVCurrentChannel::read(tlvBuf, &consumedBytes);
            break;
        case tRadioState:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVRadioState::read(tlvBuf, &consumedBytes);
            break;
        case tAdapterMac:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVAdapterMAC::read(tlvBuf, &consumedBytes);
            break;
        case tRegulatoryDomain:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVRegulatoryDomain::read(tlvBuf, &consumedBytes);
            break;
        case tNetResetParam:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVReconnectMode::read(tlvBuf, &consumedBytes);
            break;
        case tChannel:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVChannel::read(tlvBuf, &consumedBytes);
            break;
        case tTxRateCode:
            tlvs[idx] = (xppAdapterInfoTLV *)xppAdapterInfoTLVTXRateCode::read(tlvBuf, &consumedBytes);
            break;
        default:
            continue;
        }
        tlvBuf += consumedBytes;
        idx++;
    }
    this->numTlvs = idx;
}

xppAdapterInfoResponse::~xppAdapterInfoResponse()
{
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        delete this->tlvs[i];
        this->tlvs[i] = NULL;
    }
}

unsigned long xppAdapterInfoResponse::len()
{
    unsigned long len = 1;
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        len += this->tlvs[i]->len() + 2;
    }
    return xppCommand::AlignTo4(len);
}
