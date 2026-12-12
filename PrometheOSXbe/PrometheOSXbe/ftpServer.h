#pragma once

#include "socketUtility.h"
#include <xtl.h>
#include <winsockx.h>

class ftpServer {
  public:
    static bool init();
    static void close();
    static bool hasActiveConnections();

  private:
    static DWORD WINAPI listenThread(LPVOID param);
    static DWORD WINAPI connectionThread(LPVOID param);
};
