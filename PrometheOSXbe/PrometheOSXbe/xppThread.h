#pragma once

#include "xppAdapterInfo.h"
#include "xppCommand.h"
#include "xppConnect.h"
#include "xppFirmwareUpgrade.h"
#include "xppNetworkList.h"
#include "xppSettings.h"
#include "xppSocket.h"

class networkAdapter
{
  public:
    enum networkAdapterState
    {
        naNone = 0,
        naHandshake = 1,
        naHandshaking = 2,
        naHandshakeCompleted = 3,
        naDetailsRequest = 4,
        naDetailsRequested = 5,
        naDetails = 6,
        naNetworkListRequest = 7,
        naNetworkListRequested = 8,
        naNetworkList = 9,
        naConnectRequest = 10,
        naConnectRequested = 11,
        naConnected = 12,
        naConnectionError = 13,
        naXFirmwareUpgradeStartRequest = 14,
        naXFirmwareUpgradeStartRequested = 15,
        naXFirmwareUpgradeChunkRequest = 16,
        naXFirmwareUpgradeChunkRequested = 17,
        naXFirmwareUpgradeFinishRequest = 18,
        naXFirmwareUpgradeFinishRequested = 19,
        naXFirmwareUpgradeFinished = 20,
        naXRebootRequest = 21,
        naXRebootRequested = 22,
        naXFactoryResetRequest = 23,
        naXFactoryResetRequested = 24,
        naXSettingsRequest = 25,
        naXSettingsRequested = 26,
        naXSettings = 27,
        naXSettingsUpdateRequest = 28,
        naXSettingsUpdateRequested = 29,
        naTerminate = 100,
    };
    struct networkAdapterStateMachine
    {
        CRITICAL_SECTION mutex;
        networkAdapterState state;
        networkAdapterState requestedState;
        xppCommand *requestedStateAttachment;
        xppHandshakeResponse *authenticatedAdapter;
        const xppBeaconResponse *lastBeacon;
        union {
            struct
            {
            } handshake;
            struct
            {
            } handshaking;
            struct
            {
                bool beaconRequestSent;
                unsigned long sendNextBeaconAt;
            } handshakeCompleted;
            struct
            {
                const xppAdapterInfoResponse *adapterInfo;
            } details;
            struct
            {
                const xppNetworkListResponse *list;
            } networkList;
            struct
            {
                ConnectResponse response;
                xppConnectRequest *connectRequest;
            } connecting;
            struct
            {
                xppFirmwareUpgradeStartRequest *upgradeRequest;
                HANDLE firmwareUpgrade;
                unsigned long totalSentBytes;
                unsigned long totalBytes;
                xppFirmwareUpgradeResult result;
            } firmwareUpgrade;
            struct
            {
                unsigned long resetStateAt;
            } routerRebooting;
            struct
            {
                xppSettingsResponse *settings;
            } settings;
        } data;
    };
    static bool startThread();
    static void closeThread();
    static bool isRunning();
    static const networkAdapterState getAdapterState();
    static void lockStateMachine();
    static void unlockStateMachine();
    static void requestState(networkAdapterState newState, xppCommand *attachment);
    static const unsigned char *getRouterMacAddr();
    static xppHandshakeResponse *getHandshakeResponse();
    static const xppBeaconResponse *getBeaconResponse();
    static const xppAdapterInfoResponse *getAdapterInfo();
    static const xppNetworkListResponse *getNetworkList();
    static ConnectResponse getConnectionResult();
    static const xppFirmwareUpgradeResult getFirmwareUpgradeResult();
    static const xppSettingsResponse *getSettings();
    static const unsigned long getFirmwareUpgradeTotalBytes();
    static const unsigned long getFirmwareUpgradeTotalSentBytes();

  private:
    static DWORD WINAPI process(void *param);
    static void resetState(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processHandshake(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processHandshaking(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processHandshakeCompleted(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processDetailsRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processDetailsRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processDetails(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processNetworkListRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processNetworkListRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processNetworkList(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processConnectRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processConnectRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processConnected(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXFirmwareUpgradeStartRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXFirmwareUpgradeStartRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXFirmwareUpgradeChunkRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXFirmwareUpgradeChunkRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXFirmwareUpgradeFinishRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXFirmwareUpgradeFinishRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXFirmwareUpgradeFinished(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXRebootRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXFactoryResetRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXRebootRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXSettingsRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXSettingsRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXSettings(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXSettingsUpdateRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket);
    static void processXSettingsUpdateRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket);
};