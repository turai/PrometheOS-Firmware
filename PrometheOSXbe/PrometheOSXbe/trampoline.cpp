#include <xtl.h>
#include "trampoline.h"
#include "utils.h"
#include "xnet.h"

const int NOP = 0x90;
const int JMP = 0xe9;

// only expected to be used with at most 8 bytes atm
Trampoline::Trampoline(void* targetMethod, unsigned char takenBytes, void* hookMethod) {
	ASSERT(takenBytes <= 8);
	unsigned char* targetMethodThunkInspection = (unsigned char*)targetMethod;
	if (targetMethodThunkInspection[0] == JMP) {
		utils::debugPrint("Trampoline was given a thunk target\n");
		targetMethod = targetMethodThunkInspection + 5 + *(unsigned long*)(targetMethodThunkInspection + 1);
	}
	this->targetMethod = (char*)targetMethod;
	this->takenBytes = takenBytes;
	memcpy(this->originalBytes, targetMethod, 8);
	memcpy(this->trampoline, this->targetMethod, takenBytes);
	this->trampoline[takenBytes] = 0xe9;
	*(unsigned long*)&this->trampoline[takenBytes + 1] = (unsigned long)(this->targetMethod + takenBytes) - (unsigned long)(this->trampoline + takenBytes + 5);
	memcpy(this->patchBytes, this->targetMethod, 8);
	this->patchBytes[0] = JMP;
	*(unsigned long*)&this->patchBytes[1] = (unsigned long)hookMethod - ((unsigned long)this->targetMethod + 5);
}

Trampoline::~Trampoline(void) {
	this->deactivate();
}

// does it in a single instruction and probably? quicker than cmpxchg8b
void Trampoline::mmxStore8(void* dest, const void* source) {
	__asm {
		mov edi, dest
		mov esi, source
		movq mm0, qword ptr [esi]
		movq qword ptr [edi], mm0
		emms
	}
}

void Trampoline::activate() {
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	this->mmxStore8(this->targetMethod, this->patchBytes);
	KeLowerIrql(irql);
}

void Trampoline::deactivate() {
	KIRQL irql = KeRaiseIrqlToDpcLevel();
	this->mmxStore8(this->targetMethod, this->originalBytes);
	KeLowerIrql(irql);
}
