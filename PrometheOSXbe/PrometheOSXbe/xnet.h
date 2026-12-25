#pragma once

#include <xtl.h>

#ifndef RXDK
typedef UCHAR KIRQL;
typedef KIRQL *PKIRQL;
#endif

#ifndef RXDK
extern "C" KIRQL __stdcall KeRaiseIrqlToDpcLevel(void);
#endif
#define KeLowerIrql(a)      KfLowerIrql(a)

const int PKT_POOL_TAG = *(unsigned long*)"NET\x6e";
#ifdef RXDK
// RXDK's XNet is an earlier revision than the 5933 XDK's: other packet flags and packet layout, and PacketAlloc has one
// size less. RXDK-Libs, libs/libxnet/net/xnp.h (the CPacket without XNET_FEATURE_IPCFG).
const int PKTF_XMIT_INSECURE = 0x8000;
const int PKTF_XMIT_FRAME = 0x0800;
const int PKTF_TYPE_ENET = 0x0600;
// RXDK's libraries keep the XDK's C++ symbol names, this compiler makes others.
#define XDK_SYMBOL(name) __asm__(name)
#else
const int PKTF_XMIT_INSECURE = 0x8000u;
const int PKTF_XMIT_FRAME = 0x0800u; 
const int PKTF_TYPE_ENET = 0x00000006u;
const int PKTF_TYPE_XSP_VDP = 0x00000007u;
#endif

struct CEnetHdr {
	unsigned char dstMac[6];
	unsigned char srcMac[6];
	unsigned short etherType;
};
class CPacket {
public:
#ifdef RXDK
	CEnetHdr* GetEnetHdr() { return (CEnetHdr*)(this->packetData - sizeof(CEnetHdr)); }
#else
	unsigned char* GetPbDat();
	CEnetHdr* GetEnetHdr();
#endif
public:
	unsigned char* packetData;
	unsigned short cbData;
#ifdef RXDK
	unsigned short flags;
#else
	unsigned short unk;
	unsigned long flags;
#endif
	unsigned int unk2;
	void* freeFn;
};
class CXnVoid {};
#ifdef RXDK
class CXnBase {
public:
	CPacket* PacketAlloc(unsigned long tag, unsigned int uiFlags, unsigned int cbPayload, unsigned int cbPkt, void (__stdcall *freeFn)(CXnVoid*, CPacket*))
		XDK_SYMBOL("?PacketAlloc@CXnBase@@QAEPAVCPacket@@KIIIP6GXPAVCXnVoid@@PAV2@@Z@Z");
};
class CXnNic : public CXnBase {
public:
	void NicXmit(CPacket* packet) XDK_SYMBOL("?NicXmit@CXnNic@@QAEXPAVCPacket@@@Z");
};
class CXnEnet : public CXnNic {
protected:
	void EnetRecv(CPacket* packet, unsigned int ethertype) XDK_SYMBOL("?EnetRecv@CXnEnet@@IAEXPAVCPacket@@I@Z");
};
class CXn : public CXnEnet {};
extern class CXn* g_pXn XDK_SYMBOL("?g_pXn@@3PAVCXn@@A");
#else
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
#endif
