#include "xppCommand.h"

enum xppSettingType
{
    stXDKCompatibility = 0x01,
    stQosRate = 0x02,
};

class xppSettingsTLV
{
  public:
    virtual const xppSettingType type() const = 0;
    virtual void copyFrom(const xppSettingsTLV *other) = 0;
    unsigned long write(unsigned char *buf);
    virtual unsigned long len() = 0;

  protected:
    unsigned long read(const unsigned char *buf);
    virtual unsigned char *data() = 0;
};

class xppSettingsTLVXDKCompatibility : public xppSettingsTLV
{
  public:
    static xppSettingsTLVXDKCompatibility *read(const unsigned char *buf, unsigned long *nBytesConsumed);
    xppSettingsTLVXDKCompatibility();
    const xppSettingType type() const
    {
        return stXDKCompatibility;
    }
    unsigned long len()
    {
        return 1;
    }
    void copyFrom(const xppSettingsTLV *other);
    void setEnabled(bool enabled)
    {
        this->enabled = enabled;
    }
    const bool isEnabled() const
    {
        return this->enabled;
    }

  protected:
    unsigned char *data();

  private:
    bool enabled;
};

// Downlink shaping cap towards the console in Mbit/s, 0 = QoS off
class xppSettingsTLVQosRate : public xppSettingsTLV
{
  public:
    static xppSettingsTLVQosRate *read(const unsigned char *buf, unsigned long *nBytesConsumed);
    xppSettingsTLVQosRate();
    const xppSettingType type() const
    {
        return stQosRate;
    }
    unsigned long len()
    {
        return 1;
    }
    void copyFrom(const xppSettingsTLV *other);
    void setRate(unsigned char rate)
    {
        this->rate = rate;
    }
    const unsigned char getRate() const
    {
        return this->rate;
    }

  protected:
    unsigned char *data();

  private:
    unsigned char rate;
};

class xppSettingsRequest : public xppCommand
{
  public:
    OPCODE_R(xppCommandExtSettingsRequest, xppCommandExtSettingsResponse)
    xppSettingsRequest(XNADDR *xna, const unsigned char *dstMac, xppSettingType *types, unsigned char numTypes);
    ~xppSettingsRequest();
    unsigned long len();

  protected:
    void writePayload(unsigned char *);

  private:
    unsigned char numTlvs;
    xppSettingsTLV *tlvs[8];
};

class xppSettingsResponse : public xppCommand
{
  public:
    OPCODE(xppCommandExtSettingsResponse)
    xppSettingsResponse(const unsigned char *buf);
    ~xppSettingsResponse();
    unsigned long len();
    const unsigned char getNumTlvs() const
    {
        return this->numTlvs;
    }
    const xppSettingsTLV *getTLV(unsigned char i) const
    {
        return this->tlvs[i];
    }
    const xppSettingsTLV *getTLVByType(xppSettingType type) const;

  protected:
    void writePayload(unsigned char *) {};

  private:
    unsigned char numTlvs;
    xppSettingsTLV *tlvs[8];
};

class xppSettingsUpdateRequest : public xppCommand
{
  public:
    OPCODE_R(xppCommandExtUpdateSettingsRequest, xppCommandExtUpdateSettingsResponse)
    xppSettingsUpdateRequest(XNADDR *dna, const unsigned char *dstMac, xppSettingsTLV *tlvs, unsigned char numTlvs);
    ~xppSettingsUpdateRequest();
    unsigned long len();

  protected:
    void writePayload(unsigned char *);

  private:
    unsigned char numTlvs;
    xppSettingsTLV *tlvs[8];
};

class xppSettingsUpdateResponse : public xppCommand
{
  public:
    OPCODE(xppCommandExtUpdateSettingsResponse)
    xppSettingsUpdateResponse(const unsigned char *buf);
    ~xppSettingsUpdateResponse();
    unsigned long len();
    const unsigned char getNumTlvs() const
    {
        return this->numTlvs;
    }
    const xppSettingsTLV *getTLV(unsigned char i) const
    {
        return this->tlvs[i];
    }

  protected:
    void writePayload(unsigned char *) {};

  private:
    unsigned char numTlvs;
    xppSettingsTLV *tlvs[8];
};