#include "xppsocket.h"
#include "trampoline.h"
#include "utils.h"
#include "xboxinternals.h"
#include "xnet.h"
#include <xtl.h>

const BUF_SIZE = 1500;

typedef void (CXnEnet::*PMFNCXNENETENETRECV)(CPacket *, unsigned int); // member pfn
typedef void(__fastcall *PFNCXNENETENETRECV)(CXnEnet *, int /* <- dude tried to mog */, CPacket *,
                                             unsigned int); // dismembered pfn
struct CXnEnetPointerGib : CXnEnet
{
    static PMFNCXNENETENETRECV GibMePtr()
    {
        return &CXnEnetPointerGib::EnetRecv;
    }
    static void *GibMeAddr()
    {
        PMFNCXNENETENETRECV xdkMethodPtr = CXnEnetPointerGib::GibMePtr();
        void *ptr;
        memcpy(&ptr, &xdkMethodPtr, sizeof(void *));
        return ptr;
    }
};
static void *gCXnEnetRecvXDKVAddr = CXnEnetPointerGib::GibMeAddr();

static Trampoline *gTrampoline = NULL;

struct SniffedRawFrame
{
    CEnetHdr enetHdr;
    unsigned char data[1486];
    unsigned long dataLen;
    unsigned short getXid()
    {
        return *(unsigned short *)&this->data[8];
    }
};

static SniffedRawFrame gSniffedFrames[16] = {0};
static volatile unsigned long gSniffedFrameBufHead = 0;
static volatile unsigned long gSniffedFrameBufTail = 0;

static xppSocket *gXppSocket = NULL;

xppSocket *xppSocket::acquire()
{
    if (gXppSocket != NULL)
    {
        gXppSocket->refs++; // temu sharedptr
        return gXppSocket;
    }
    gXppSocket = new xppSocket();
    gXppSocket->refs = 1;
    return gXppSocket;
}

xppSocket::xppSocket()
{
    // only hook when this "socket" is used
    if (gTrampoline == NULL)
    {
        gTrampoline = new Trampoline((void *)gCXnEnetRecvXDKVAddr, 8, (void *)&xppSocket::CXnEnetRecvInterceptor);
    }
    gTrampoline->activate();
    XNetGetTitleXnAddr(&this->xna);
    this->lastSentCommand = NULL;
}

xppSocket::~xppSocket(void)
{
    gTrampoline->deactivate();
    gXppSocket = NULL;
}

void xppSocket::release()
{
    if (--this->refs == 0)
    {
        delete this;
    }
}

void xppSocket::cancel()
{
    if (this->lastSentCommand != NULL)
    {
		if (this->deallocLastSentCommand)
		{
			delete this->lastSentCommand;
		}
		this->lastSentCommand = NULL;
    }
}

xppPollResult xppSocket::pollReply(const xppCommand **ppReply)
{
    if (this->lastSentCommand == NULL)
    {
        return xprNoPendingRequest;
    }
    unsigned short expectedXid = htons(this->lastSentCommand->getXid());
    xppCommand *response;
    while (gSniffedFrameBufHead != gSniffedFrameBufTail)
    {
        SniffedRawFrame *frame = &gSniffedFrames[gSniffedFrameBufTail % 16];
        if (frame->getXid() == expectedXid)
        {
            response = xppCommand::readPacket(this->lastSentCommand, &frame->enetHdr, frame->data);
            if (response == NULL)
            {
                gSniffedFrameBufTail++;
                continue;
            }
            if (response->opcode() != this->lastSentCommand->expectedRspOpcode())
            {
                gSniffedFrameBufTail++;
                delete response;
                response = NULL;
                continue;
            }
            gSniffedFrameBufTail++;
            *ppReply = response;
			if (this->deallocLastSentCommand) {
				delete this->lastSentCommand;
			}
            this->lastSentCommand = NULL;
            return xprOk;
        }
        gSniffedFrameBufTail++;
    }
    if ((long)(GetTickCount() - this->sentAt) > (long)this->timeout)
    {
        if (this->remainingRetries > 0)
        {
            this->remainingRetries--;
            this->send(this->lastSentCommand);
            return xprPending;
        }
		if (this->deallocLastSentCommand) {
			delete this->lastSentCommand;
		}
        this->lastSentCommand = NULL;
        return xprTimedOut;
    }
    return xprPending;
}

bool xppSocket::sendCommand(xppCommand *command, unsigned char retries, unsigned long timeout, bool deallocCommand)
{
    if (this->lastSentCommand != NULL)
    {
        return false;
    }
    this->lastSentCommand = command;
	this->deallocLastSentCommand = deallocCommand;
    this->remainingRetries = retries;
    this->timeout = timeout;
    this->send(command);
    return true;
}

void xppSocket::send(xppCommand *command)
{
    unsigned int packetLen = command->len();
    CPacket *packet = g_pXn->PacketAlloc(PKT_POOL_TAG, PKTF_TYPE_ENET, packetLen, 0, 0, NULL);
    ASSERT(packet != NULL);
    // some sculpting still required but if it works it works
    packet->cbData = packetLen + 12;
    command->writePacket(packet->GetEnetHdr(), packet->packetData);
    gSniffedFrameBufTail = gSniffedFrameBufHead;
    this->sentAt = GetTickCount();
    KIRQL irql = KeRaiseIrqlToDpcLevel();
    g_pXn->NicXmit(packet);
    KeLowerIrql(irql);
}

void __fastcall xppSocket::CXnEnetRecvInterceptor(CXnEnet *thiz, int, CPacket *packet, unsigned int ethertype)
{
    if (ethertype == 0x6f88)
    {
        unsigned long bufHead = gSniffedFrameBufHead;
        if (bufHead - gSniffedFrameBufTail < 16)
        {
            CEnetHdr *enetHdr = packet->GetEnetHdr();
            unsigned short dataLen = min(packet->cbData, 1486);
            SniffedRawFrame *frame = &gSniffedFrames[bufHead % 16];
            memcpy(&frame->enetHdr, enetHdr, sizeof(CEnetHdr));
            memcpy(frame->data, packet->packetData, dataLen);
            frame->dataLen = dataLen;
            gSniffedFrameBufHead = bufHead + 1;
        }
    }
    ((PFNCXNENETENETRECV)gTrampoline->getTrampoline())(thiz, 0, packet, ethertype);
}
