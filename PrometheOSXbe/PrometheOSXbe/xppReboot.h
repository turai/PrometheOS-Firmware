#include "xppCommand.h"

class xppRebootRequest : public xppCommand
{
  public:
    OPCODE_R(xppCommandExtRebootRequest, xppCommandExtRebootResponse)
    xppRebootRequest(XNADDR *xna, const unsigned char *dstMac);
    unsigned long len()
    {
        return 0;
    }

  protected:
    void writePayload(unsigned char *)
    {
    }
};

class xppRebootResponse : public xppCommand
{
  public:
    OPCODE(xppCommandExtRebootResponse)
    xppRebootResponse(const unsigned char *buf);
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