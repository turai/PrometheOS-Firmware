#include "xppSettings.h"
#include "utils.h"

unsigned long xppSettingsTLV::write(unsigned char *buf)
{
    *buf = (unsigned char)this->type();
    unsigned long len = this->len();
    *(buf + 1) = (unsigned char)len;
    memcpy(buf + 2, this->data(), len);
    return len + 2;
}

unsigned long xppSettingsTLV::read(const unsigned char *buf)
{
    ASSERT((unsigned char)this->type() == *buf);
    unsigned char len = *(buf + 1);
    unsigned char *pData = this->data();
    memcpy(pData, buf + 2, len);
    return len + 2;
}

xppSettingsTLVXDKCompatibility::xppSettingsTLVXDKCompatibility() : xppSettingsTLV()
{
    this->enabled = false;
}

xppSettingsTLVXDKCompatibility *xppSettingsTLVXDKCompatibility::read(const unsigned char *buf,
                                                                     unsigned long *nBytesConsumed)
{
    xppSettingsTLVXDKCompatibility *thiz = new xppSettingsTLVXDKCompatibility();
    *nBytesConsumed = thiz->xppSettingsTLV::read(buf);
    return thiz;
}

unsigned char *xppSettingsTLVXDKCompatibility::data()
{
    return (unsigned char *)&this->enabled;
}

void xppSettingsTLVXDKCompatibility::copyFrom(const xppSettingsTLV *other)
{
    ASSERT(other->type() == this->type());
    const xppSettingsTLVXDKCompatibility *otherXdkCompat = (const xppSettingsTLVXDKCompatibility *)other;
    this->enabled = otherXdkCompat->enabled;
}

xppSettingsTLVQosRate::xppSettingsTLVQosRate() : xppSettingsTLV()
{
    this->rate = 0;
}

xppSettingsTLVQosRate *xppSettingsTLVQosRate::read(const unsigned char *buf, unsigned long *nBytesConsumed)
{
    xppSettingsTLVQosRate *thiz = new xppSettingsTLVQosRate();
    *nBytesConsumed = thiz->xppSettingsTLV::read(buf);
    return thiz;
}

unsigned char *xppSettingsTLVQosRate::data()
{
    return &this->rate;
}

void xppSettingsTLVQosRate::copyFrom(const xppSettingsTLV *other)
{
    ASSERT(other->type() == this->type());
    this->rate = ((const xppSettingsTLVQosRate *)other)->rate;
}

xppSettingsRequest::xppSettingsRequest(XNADDR *xna, const unsigned char *dstMac, xppSettingType *types,
                                       unsigned char numTypes)
    : xppCommand(xna, dstMac)
{
    unsigned char idx = 0;
    for (unsigned char i = 0; i < numTypes; i++)
    {
        switch (types[i])
        {
        case stXDKCompatibility:
            this->tlvs[idx] = (xppSettingsTLV *)new xppSettingsTLVXDKCompatibility();
            break;
        case stQosRate:
            this->tlvs[idx] = (xppSettingsTLV *)new xppSettingsTLVQosRate();
            break;
        default:
            continue;
        }
        idx++;
    }
    this->numTlvs = idx;
}

xppSettingsRequest::~xppSettingsRequest()
{
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        delete this->tlvs[i];
        this->tlvs[i] = NULL;
    }
}

unsigned long xppSettingsRequest::len()
{
    unsigned long len = 1;
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        len += this->tlvs[i]->len() + 2;
    }
    return xppCommand::AlignTo4(len);
}

void xppSettingsRequest::writePayload(unsigned char *buf)
{
    *buf = this->numTlvs;
    unsigned char *tlvBuf = buf + 1;
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        xppSettingsTLV *tlv = this->tlvs[i];
        tlvBuf += tlv->write(tlvBuf);
    }
}

xppSettingsResponse::xppSettingsResponse(const unsigned char *buf)
{
    const char numTlvs = min(8, *buf);
    const unsigned char *tlvBuf = buf + 1;
    unsigned char idx = 0;
    unsigned long consumedBytes = 0;
    xppSettingType type;
    for (unsigned char i = 0; i < numTlvs; i++)
    {
        type = (xppSettingType)*tlvBuf;
        switch (type)
        {
        case stXDKCompatibility:
            tlvs[idx] = (xppSettingsTLV *)xppSettingsTLVXDKCompatibility::read(tlvBuf, &consumedBytes);
            break;
        case stQosRate:
            tlvs[idx] = (xppSettingsTLV *)xppSettingsTLVQosRate::read(tlvBuf, &consumedBytes);
            break;
        default:
            // unknown setting: skip tag, length and value
            tlvBuf += 2 + tlvBuf[1];
            continue;
        }
        tlvBuf += consumedBytes;
        idx++;
    }
    this->numTlvs = idx;
}

xppSettingsResponse::~xppSettingsResponse()
{
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        delete this->tlvs[i];
        this->tlvs[i] = NULL;
    }
}

unsigned long xppSettingsResponse::len()
{
    unsigned long len = 1;
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        len += this->tlvs[i]->len() + 2;
    }
    return xppCommand::AlignTo4(len);
}

const xppSettingsTLV *xppSettingsResponse::getTLVByType(xppSettingType type) const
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

xppSettingsUpdateRequest::xppSettingsUpdateRequest(XNADDR *xna, const unsigned char *dstMac, xppSettingsTLV *tlvs,
                                                   unsigned char numTlvs)
    : xppCommand(xna, dstMac)
{
    this->numTlvs = numTlvs;
    for (unsigned char i = 0; i < numTlvs; i++)
    {
        this->tlvs[i] = tlvs + i;
    }
}

xppSettingsUpdateRequest::~xppSettingsUpdateRequest()
{
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        delete this->tlvs[i];
        this->tlvs[i] = NULL;
    }
}

unsigned long xppSettingsUpdateRequest::len()
{
    unsigned long len = 1;
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        len += this->tlvs[i]->len() + 2;
    }
    return xppCommand::AlignTo4(len);
}

void xppSettingsUpdateRequest::writePayload(unsigned char *buf)
{
    *buf = this->numTlvs;
    unsigned char *tlvBuf = buf + 1;
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        xppSettingsTLV *tlv = this->tlvs[i];
        tlvBuf += tlv->write(tlvBuf);
    }
}

xppSettingsUpdateResponse::xppSettingsUpdateResponse(const unsigned char *buf)
{
    const char numTlvs = min(8, *buf);
    const unsigned char *tlvBuf = buf + 1;
    unsigned char idx = 0;
    unsigned long consumedBytes = 0;
    xppSettingType type;
    for (unsigned char i = 0; i < numTlvs; i++)
    {
        type = (xppSettingType)*tlvBuf;
        switch (type)
        {
        case stXDKCompatibility:
            tlvs[idx] = (xppSettingsTLV *)xppSettingsTLVXDKCompatibility::read(tlvBuf, &consumedBytes);
            break;
        case stQosRate:
            tlvs[idx] = (xppSettingsTLV *)xppSettingsTLVQosRate::read(tlvBuf, &consumedBytes);
            break;
        default:
            // unknown setting: skip tag, length and value
            tlvBuf += 2 + tlvBuf[1];
            continue;
        }
        tlvBuf += consumedBytes;
        idx++;
    }
    this->numTlvs = idx;
}

xppSettingsUpdateResponse::~xppSettingsUpdateResponse()
{
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        delete this->tlvs[i];
        this->tlvs[i] = NULL;
    }
}

unsigned long xppSettingsUpdateResponse::len()
{
    unsigned long len = 1;
    for (unsigned char i = 0; i < this->numTlvs; i++)
    {
        len += this->tlvs[i]->len() + 2;
    }
    return xppCommand::AlignTo4(len);
}