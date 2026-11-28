#include "xppCommand.h"

class xppResetRequest : public xppCommand
{
  public:
    OPCODE_R(xppCommandExtResetRequest, xppCommandExtResetResponse)
    xppResetRequest(XNADDR *xna, const unsigned char *dstMac);
    unsigned long len()
    {
        return 0;
    }

  protected:
    void writePayload(unsigned char *)
    {
    }
};

class xppResetResponse : public xppCommand
{
  public:
    OPCODE(xppCommandExtResetResponse)
    xppResetResponse(const unsigned char *buf);
    unsigned long len()
    {
        return 4;
    }
    const bool wasSuccessful()
    {
        return this->success;
    }

  protected:
    void writePayload(unsigned char *)
    {
    }

  private:
    bool success;
};