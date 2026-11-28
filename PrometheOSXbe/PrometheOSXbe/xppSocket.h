#pragma once

#include "trampoline.h"
#include "xboxinternals.h"
#include "xnet.h"
#include "xppCommand.h"
#include <xtl.h>

enum xppPollResult
{
    xprOk = 0,
    xprNoPendingRequest = -1,
    xprTimedOut = -2,
    xprPending = -3,
};

class xppSocket
{
  public:
    static xppSocket *acquire();
    void release();
    xppPollResult pollReply(const xppCommand **ppReply);
    bool sendCommand(xppCommand *command, unsigned char retries, unsigned long timeout, bool deallocCommand = true);
    void cancel();
    XNADDR *getXNAddr()
    {
        return &this->xna;
    };

  private:
    static void __fastcall CXnEnetRecvInterceptor(CXnEnet *thiz, int, CPacket *packet, unsigned int ethertype);
    SOCKET sock;
    unsigned long refs;
    XNADDR xna;
    xppSocket();
    ~xppSocket();
    void send(xppCommand *command);

    xppCommand *lastSentCommand;
	bool deallocLastSentCommand;
    unsigned char remainingRetries;
    unsigned long sentAt;
    unsigned long timeout;
};
