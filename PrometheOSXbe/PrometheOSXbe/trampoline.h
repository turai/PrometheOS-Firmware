#pragma once

class Trampoline
{
public:
	Trampoline(void* targetMethod, unsigned char takenBytes, void* hookMethod);
	~Trampoline(void);
	void activate();
	void deactivate();
	void* getTargetMethod() { return (void*)this->targetMethod; }
	void* getTrampoline() { return (void*)this->trampoline; }
private:
	char* targetMethod;
	unsigned long takenBytes;
	char trampoline[32];
	unsigned char originalBytes[16];
	unsigned char patchBytes[16];
	void mmxStore8(void* dest, const void* source);
};
