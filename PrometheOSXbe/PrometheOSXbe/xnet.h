#pragma once

#include <xtl.h>

typedef UCHAR KIRQL;
typedef KIRQL *PKIRQL;

extern "C" KIRQL __stdcall KeRaiseIrqlToDpcLevel(void);
#define KeLowerIrql(a)      KfLowerIrql(a)

const PKT_POOL_TAG = *(unsigned long*)"NET\x6e";
const PKTF_XMIT_INSECURE = 0x8000u;
const PKTF_XMIT_FRAME = 0x0800u; 
const PKTF_TYPE_ENET = 0x00000006u;
const PKTF_TYPE_XSP_VDP = 0x00000007u;

struct CEnetHdr {
	unsigned char dstMac[6];
	unsigned char srcMac[6];
	unsigned short etherType;
};
class CPacket {
public:
	unsigned char* GetPbDat();
	CEnetHdr* GetEnetHdr();
public:
	unsigned char* packetData;
	unsigned short cbData;
	unsigned short unk;
	unsigned long flags;
	unsigned int unk2;
	void* freeFn;
};
class CXnVoid {};
class CXnBase {
public:
	CPacket* PacketAlloc(unsigned long tag, unsigned long uiFlags, unsigned int cbPayload, unsigned int cbPkt, unsigned int headerOffset, void (CXnVoid::*freeFn)(CPacket*));
	void PacketFree(CPacket* packet);
};
class CXnNic : public CXnBase {
public:
	void NicXmit(CPacket* packet);
};
class CXnEnet : public CXnNic {
protected:
	void EnetRecv(CPacket* packet, unsigned int ethertype);
};
class CXn : public CXnEnet {};
extern class CXn* g_pXn;

