#include "xppThread.h"
#include "utils.h"
#include "xppReboot.h"
#include "xppReset.h"

namespace
{
HANDLE mThread = NULL;
networkAdapter::networkAdapterStateMachine mStateMachine;
} // namespace

bool networkAdapter::startThread()
{
    if (mThread != NULL)
    {
        return false;
    }
    memset(&mStateMachine, 0, sizeof(mStateMachine));
    InitializeCriticalSection(&mStateMachine.mutex);
    mStateMachine.state = naHandshake;
    mThread = CreateThread(0, 0, (LPTHREAD_START_ROUTINE)process, (void *)&mStateMachine, 0, NULL);
    return mThread != NULL;
}

void networkAdapter::closeThread()
{
    lockStateMachine();
    mStateMachine.requestedState = naTerminate;
    unlockStateMachine();
    WaitForSingleObject(mThread, INFINITE);
    CloseHandle(mThread);
    mThread = NULL;
    DeleteCriticalSection(&mStateMachine.mutex);
}

bool networkAdapter::isRunning()
{
    return mThread != NULL;
}

void networkAdapter::lockStateMachine()
{
    if (mThread == NULL)
    {
        return;
    }
    EnterCriticalSection(&mStateMachine.mutex);
}

void networkAdapter::unlockStateMachine()
{
    if (mThread == NULL)
    {
        return;
    }
    LeaveCriticalSection(&mStateMachine.mutex);
}

void networkAdapter::requestState(networkAdapterState newState, xppCommand *attachment)
{
    mStateMachine.requestedState = newState;
    if (mStateMachine.requestedStateAttachment != NULL)
    {
        delete mStateMachine.requestedStateAttachment;
    }
    mStateMachine.requestedStateAttachment = attachment;
}

const networkAdapter::networkAdapterState networkAdapter::getAdapterState()
{
    return mStateMachine.state;
}

const unsigned char *networkAdapter::getRouterMacAddr()
{
    if (mThread == NULL)
    {
        return NULL;
    }
    return mStateMachine.authenticatedAdapter->getSender();
}

xppHandshakeResponse *networkAdapter::getHandshakeResponse()
{
    if (mThread == NULL)
    {
        return NULL;
    }
    return mStateMachine.authenticatedAdapter;
}

const xppBeaconResponse *networkAdapter::getBeaconResponse()
{
    if (mThread == NULL)
    {
        return NULL;
    }
    return mStateMachine.lastBeacon;
}

const xppAdapterInfoResponse *networkAdapter::getAdapterInfo()
{
    if (mThread == NULL)
    {
        return NULL;
    }
    if (mStateMachine.state == naDetails)
    {
        return mStateMachine.data.details.adapterInfo;
    }
    return NULL;
}

const xppNetworkListResponse *networkAdapter::getNetworkList()
{
    if (mThread == NULL)
    {
        return NULL;
    }
    if (mStateMachine.state == naNetworkList)
    {
        return mStateMachine.data.networkList.list;
    }
    return NULL;
}

ConnectResponse networkAdapter::getConnectionResult()
{
    if (mThread == NULL)
    {
        return creError;
    }
    if (mStateMachine.state == naConnected || mStateMachine.state == naConnectionError)
    {
        return mStateMachine.data.connecting.response;
    }
    return creError;
}

const xppFirmwareUpgradeResult networkAdapter::getFirmwareUpgradeResult()
{
    if (mThread == NULL)
    {
        return fwupgUnknown;
    }
    switch (mStateMachine.state)
    {
    case naXFirmwareUpgradeStartRequest:
    case naXFirmwareUpgradeStartRequested:
    case naXFirmwareUpgradeChunkRequest:
    case naXFirmwareUpgradeChunkRequested:
    case naXFirmwareUpgradeFinishRequest:
    case naXFirmwareUpgradeFinishRequested:
    case naXFirmwareUpgradeFinished:
        return mStateMachine.data.firmwareUpgrade.result;
    default:
        return fwupgUnknown;
    }
}

const xppSettingsResponse *networkAdapter::getSettings()
{
    if (mThread == NULL)
    {
        return NULL;
    }
    switch (mStateMachine.state)
    {
    case naXSettings:
    case naXSettingsUpdateRequest:
    case naXSettingsUpdateRequested:
        return mStateMachine.data.settings.settings;
    default:
        return NULL;
    }
}

const unsigned long networkAdapter::getFirmwareUpgradeTotalBytes()
{
    if (mThread == NULL)
    {
        return 0;
    }
    switch (mStateMachine.state)
    {
    case naXFirmwareUpgradeStartRequest:
    case naXFirmwareUpgradeStartRequested:
    case naXFirmwareUpgradeChunkRequest:
    case naXFirmwareUpgradeChunkRequested:
    case naXFirmwareUpgradeFinishRequest:
    case naXFirmwareUpgradeFinishRequested:
    case naXFirmwareUpgradeFinished:
        return mStateMachine.data.firmwareUpgrade.totalBytes;
        break;
    default:
        return 0;
    }
}

const unsigned long networkAdapter::getFirmwareUpgradeTotalSentBytes()
{
    if (mThread == NULL)
    {
        return 0;
    }
    switch (mStateMachine.state)
    {
    case naXFirmwareUpgradeStartRequest:
    case naXFirmwareUpgradeStartRequested:
    case naXFirmwareUpgradeChunkRequest:
    case naXFirmwareUpgradeChunkRequested:
    case naXFirmwareUpgradeFinishRequest:
    case naXFirmwareUpgradeFinishRequested:
    case naXFirmwareUpgradeFinished:
        return mStateMachine.data.firmwareUpgrade.totalSentBytes;
        break;
    default:
        return 0;
    }
}

void networkAdapter::resetState(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    socket->cancel();
    delete stateMachine->authenticatedAdapter;
    stateMachine->authenticatedAdapter = NULL;
    delete stateMachine->lastBeacon;
    stateMachine->lastBeacon = NULL;
    switch (stateMachine->state)
    {
    case naDetails:
    case naDetailsRequested:
        delete stateMachine->data.details.adapterInfo;
        stateMachine->data.details.adapterInfo = NULL;
        break;
    case naNetworkList:
    case naNetworkListRequested:
        delete stateMachine->data.networkList.list;
        stateMachine->data.networkList.list = NULL;
        break;
    case naConnectRequest:
    case naConnectRequested:
        delete stateMachine->data.connecting.connectRequest;
        stateMachine->data.connecting.connectRequest = NULL;
        break;
    case naXFirmwareUpgradeStartRequest:
        delete stateMachine->data.firmwareUpgrade.upgradeRequest;
        stateMachine->data.firmwareUpgrade.upgradeRequest = NULL;
        break;
    case naXFirmwareUpgradeStartRequested:
    case naXFirmwareUpgradeChunkRequest:
    case naXFirmwareUpgradeChunkRequested:
    case naXFirmwareUpgradeFinishRequest:
    case naXFirmwareUpgradeFinishRequested:
    case naXFirmwareUpgradeFinished:
        if (stateMachine->data.firmwareUpgrade.firmwareUpgrade != NULL)
        {
            CloseHandle(stateMachine->data.firmwareUpgrade.firmwareUpgrade);
            stateMachine->data.firmwareUpgrade.firmwareUpgrade = NULL;
        }
        break;
    case naXSettings:
    case naXSettingsRequested:
    case naXSettingsUpdateRequest:
    case naXSettingsUpdateRequested:
        delete stateMachine->data.settings.settings;
        stateMachine->data.settings.settings = NULL;
        break;
    default:
        break;
    }
    stateMachine->state = naHandshake;
    stateMachine->requestedState = naNone;
    delete stateMachine->requestedStateAttachment;
    stateMachine->requestedStateAttachment = NULL;
}

void networkAdapter::processHandshake(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    xppCommand *handshakeRequest = new xppHandshakeRequest(socket->getXNAddr());
    if (!socket->sendCommand(handshakeRequest, 2, 3000))
    {
        delete handshakeRequest;
        resetState(stateMachine, socket);
        return;
    }
    stateMachine->state = naHandshaking;
}

void networkAdapter::processHandshaking(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    const xppCommand *reply;
    switch (socket->pollReply(&reply))
    {
    case xprPending:
        break;
    case xprOk: {
        if (reply == NULL)
        {
            stateMachine->state = naHandshake;
            return;
        }
        xppHandshakeResponse *handshakeResponse = (xppHandshakeResponse *)reply->as<xppHandshakeResponse>();
        if (handshakeResponse == NULL)
        {
            delete reply;
            stateMachine->state = naHandshake;
            return;
        }
        stateMachine->state = naHandshakeCompleted;
        stateMachine->authenticatedAdapter = handshakeResponse;
        stateMachine->data.handshakeCompleted.sendNextBeaconAt = GetTickCount();
        stateMachine->data.handshakeCompleted.beaconRequestSent = false;
        break;
    }
    default:
        stateMachine->state = naHandshake;
    }
}

void networkAdapter::processHandshakeCompleted(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    if (!stateMachine->data.handshakeCompleted.beaconRequestSent &&
        (long)(GetTickCount() - stateMachine->data.handshakeCompleted.sendNextBeaconAt) > 0)
    {
        xppCommand *beaconRequest =
            new xppBeaconRequest(socket->getXNAddr(), stateMachine->authenticatedAdapter->getSender());
        // allow retries with a longer timeout unlike xonlinedash, fixes an
        // abrupt rehandshake after cancelling a network scan
        if (!socket->sendCommand(beaconRequest, 3, 5000))
        {
            delete beaconRequest;
            resetState(stateMachine, socket);
            return;
        }
        stateMachine->data.handshakeCompleted.beaconRequestSent = true;
    }
    else if (stateMachine->data.handshakeCompleted.beaconRequestSent)
    {
        const xppCommand *reply;
        switch (socket->pollReply(&reply))
        {
        case xprPending:
            break;
        case xprOk: {
            if (reply == NULL)
            {
                resetState(stateMachine, socket);
                return;
            }
            const xppBeaconResponse *beaconResponse = reply->as<xppBeaconResponse>();
            if (beaconResponse == NULL)
            {
                delete reply;
                resetState(stateMachine, socket);
                return;
            }
            delete stateMachine->lastBeacon;
            stateMachine->lastBeacon = beaconResponse;
            stateMachine->data.handshakeCompleted.beaconRequestSent = false;
            stateMachine->data.handshakeCompleted.sendNextBeaconAt = GetTickCount() + 1000;
            break;
        }
        default:
            resetState(stateMachine, socket);
            return;
        }
    }
    switch (stateMachine->requestedState)
    {
    case naHandshakeCompleted:
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        break;
    case naDetailsRequest:
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
        stateMachine->state = naDetailsRequest;
        stateMachine->data.details.adapterInfo = NULL;
        break;
    case naNetworkListRequest:
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
        stateMachine->state = naNetworkListRequest;
        stateMachine->data.networkList.list = NULL;
        break;
    case naXFirmwareUpgradeStartRequest: {
        stateMachine->requestedState = naNone;
        if (stateMachine->requestedStateAttachment == NULL)
        {
            goto na_hsc_bad_input;
        }
        xppFirmwareUpgradeStartRequest *firmwareUpgradeStartRequest =
            stateMachine->requestedStateAttachment->as<xppFirmwareUpgradeStartRequest>();
        if (firmwareUpgradeStartRequest == NULL)
        {
            goto na_hsc_bad_input;
        }
        stateMachine->requestedStateAttachment = NULL;
        stateMachine->state = naXFirmwareUpgradeStartRequest;
        stateMachine->data.firmwareUpgrade.upgradeRequest = firmwareUpgradeStartRequest;
        stateMachine->data.firmwareUpgrade.firmwareUpgrade = NULL;
        stateMachine->data.firmwareUpgrade.totalBytes = 0;
        stateMachine->data.firmwareUpgrade.totalSentBytes = 0;
        stateMachine->data.firmwareUpgrade.result = fwupgUnknown;
        break;
    }
    case naXRebootRequest:
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->state = naXRebootRequest;
        break;
    case naXFactoryResetRequest:
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->state = naXFactoryResetRequest;
        break;
    case naXSettingsRequest:
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->state = naXSettingsRequest;
        break;
    default:
    na_hsc_bad_input:
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
    }
}

void networkAdapter::processDetailsRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    xppAdapterInfoType types[13] = {tConnectionState,  tNetworkMode, tRadioChannel,   tBssid,      tSsid,
                                    tAuthType,         tEncTypeEcho, tCurrentChannel, tRadioState, tAdapterMac,
                                    tRegulatoryDomain, tChannel,     tTxRateCode};
    xppCommand *adapterInfoRequest =
        new xppAdapterInfoRequest(socket->getXNAddr(), stateMachine->authenticatedAdapter->getSender(), types, 13);
    socket->cancel();
    if (!socket->sendCommand(adapterInfoRequest, 0, 3000))
    {
        delete adapterInfoRequest;
        resetState(stateMachine, socket);
        return;
    }
    stateMachine->state = naDetailsRequested;
    stateMachine->data.details.adapterInfo = NULL;
}

void networkAdapter::processDetailsRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    const xppCommand *reply;
    switch (socket->pollReply(&reply))
    {
    case xprPending:
        break;
    case xprOk: {
        if (reply == NULL)
        {
            resetState(stateMachine, socket);
            return;
        }
        const xppAdapterInfoResponse *adapterInfoResponse = reply->as<xppAdapterInfoResponse>();
        if (adapterInfoResponse == NULL)
        {
            delete reply;
            resetState(stateMachine, socket);
            return;
        }
        stateMachine->state = naDetails;
        stateMachine->data.details.adapterInfo = adapterInfoResponse;
        break;
    }
    default:
        resetState(stateMachine, socket);
        return;
    }
    switch (stateMachine->requestedState)
    {
    case naHandshakeCompleted:
        delete stateMachine->data.details.adapterInfo;
        stateMachine->data.details.adapterInfo = NULL;
        stateMachine->state = naHandshakeCompleted;
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
        stateMachine->data.handshakeCompleted.beaconRequestSent = false;
        stateMachine->data.handshakeCompleted.sendNextBeaconAt = GetTickCount();
        socket->cancel();
        break;
    default:
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
    }
}

void networkAdapter::processDetails(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    if (stateMachine->data.details.adapterInfo == NULL)
    {
        const xppCommand *reply;
        switch (socket->pollReply(&reply))
        {
        case xprPending:
            break;
        case xprOk: {
            if (reply == NULL)
            {
                resetState(stateMachine, socket);
                return;
            }
            const xppAdapterInfoResponse *adapterInfoResponse = reply->as<xppAdapterInfoResponse>();
            if (adapterInfoResponse == NULL)
            {
                delete reply;
                resetState(stateMachine, socket);
                return;
            }
            stateMachine->data.details.adapterInfo = adapterInfoResponse;
            break;
        }
        default:
            resetState(stateMachine, socket);
            return;
        }
    }
    switch (stateMachine->requestedState)
    {
    case naHandshakeCompleted:
        delete stateMachine->data.details.adapterInfo;
        stateMachine->data.details.adapterInfo = NULL;
        stateMachine->state = naHandshakeCompleted;
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
        stateMachine->data.handshakeCompleted.beaconRequestSent = false;
        stateMachine->data.handshakeCompleted.sendNextBeaconAt = GetTickCount();
        socket->cancel();
        break;
    default:
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
    }
}

void networkAdapter::processNetworkListRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    xppCommand *networkListRequest =
        new xppNetworkListRequest(socket->getXNAddr(), stateMachine->authenticatedAdapter->getSender());
    socket->cancel();
    if (!socket->sendCommand(networkListRequest, 0, 10000))
    {
        delete networkListRequest;
        resetState(stateMachine, socket);
        return;
    }
    stateMachine->state = naNetworkListRequested;
    stateMachine->data.networkList.list = NULL;
}

void networkAdapter::processNetworkListRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    const xppCommand *reply;
    switch (socket->pollReply(&reply))
    {
    case xprPending:
        break;
    case xprOk: {
        if (reply == NULL)
        {
            resetState(stateMachine, socket);
            return;
        }
        const xppNetworkListResponse *networkListResponse = reply->as<xppNetworkListResponse>();
        if (networkListResponse == NULL)
        {
            delete reply;
            resetState(stateMachine, socket);
            return;
        }
        stateMachine->state = naNetworkList;
        stateMachine->data.networkList.list = networkListResponse;
        break;
    }
    default:
        resetState(stateMachine, socket);
        return;
    }
    switch (stateMachine->requestedState)
    {
    case naHandshakeCompleted:
        delete stateMachine->data.networkList.list;
        stateMachine->state = naHandshakeCompleted;
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
        stateMachine->data.handshakeCompleted.beaconRequestSent = false;
        stateMachine->data.handshakeCompleted.sendNextBeaconAt = GetTickCount();
        socket->cancel();
        break;
    default:
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
    }
}

void networkAdapter::processNetworkList(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    switch (stateMachine->requestedState)
    {
    case naNetworkListRequest:
        delete stateMachine->data.networkList.list;
        stateMachine->data.networkList.list = NULL;
        stateMachine->state = naNetworkListRequest;
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
        break;
    case naConnectRequest: {
        if (stateMachine->requestedStateAttachment == NULL)
        {
            goto na_nl_bad_input;
        }
        xppConnectRequest *connectRequest = stateMachine->requestedStateAttachment->as<xppConnectRequest>();
        if (connectRequest == NULL)
        {
            goto na_nl_bad_input;
        }
        delete stateMachine->data.networkList.list;
        stateMachine->data.networkList.list = NULL;
        stateMachine->requestedStateAttachment = NULL;
        stateMachine->requestedState = naNone;
        stateMachine->data.connecting.connectRequest = connectRequest;
        stateMachine->data.connecting.response = creError;
        stateMachine->state = naConnectRequest;
        break;
    }
    case naHandshakeCompleted: {
    na_nl_bad_input:
        delete stateMachine->data.networkList.list;
        stateMachine->data.networkList.list = NULL;
        stateMachine->state = naHandshakeCompleted;
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
        stateMachine->data.handshakeCompleted.beaconRequestSent = false;
        stateMachine->data.handshakeCompleted.sendNextBeaconAt = GetTickCount();
        break;
    }
    default:
        break;
    }
}

void networkAdapter::processConnectRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    xppConnectRequest *connectRequest = stateMachine->data.connecting.connectRequest;
    if (connectRequest == NULL)
    {
        resetState(stateMachine, socket);
        return;
    }
    socket->cancel();
    if (!socket->sendCommand(connectRequest, 3, 10000, false)) // keep connect req and update the ui on success
    {
        delete connectRequest;
        stateMachine->data.connecting.connectRequest = NULL;
        resetState(stateMachine, socket);
        return;
    }
    stateMachine->state = naConnectRequested;
}

void networkAdapter::processConnectRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    const xppCommand *reply;
    switch (socket->pollReply(&reply))
    {
    case xprPending:
        break;
    case xprOk: {
        if (reply == NULL)
        {
            resetState(stateMachine, socket);
            return;
        }
        const xppConnectResponse *connectResponse = reply->as<xppConnectResponse>();
        if (connectResponse == NULL)
        {
            delete reply;
            resetState(stateMachine, socket);
            return;
        }
        const ConnectResponse response = connectResponse->getResponse();
        delete connectResponse;
        stateMachine->data.connecting.response = response;
        switch (response)
        {
        case creSuccess: {
            xppConnectRequest *connectRequest = stateMachine->data.connecting.connectRequest;
            xppHandshakeResponse *handshakeResponse = stateMachine->authenticatedAdapter;
            if (connectRequest != NULL && handshakeResponse != NULL)
            {
                xppConnectTLVSsid *ssidTlv = (xppConnectTLVSsid *)connectRequest->getTLVByType(ctSsid);
                if (ssidTlv != NULL)
                {
                    handshakeResponse->setSSID(ssidTlv->getSSID());
                }
                xppConnectTLVBssid *bssidTlv = (xppConnectTLVBssid *)connectRequest->getTLVByType(ctBssid);
                if (bssidTlv != NULL)
                {
                    handshakeResponse->setBSSID(bssidTlv->getBSSID());
                }
                xppConnectTLVChannel *channelTlv = (xppConnectTLVChannel *)connectRequest->getTLVByType(ctChannel);
                if (channelTlv != NULL)
                {
                    handshakeResponse->setChannel((unsigned char)channelTlv->getChannel());
                }
                xppConnectTLVOperatingMode *operatingModeTlv =
                    (xppConnectTLVOperatingMode *)connectRequest->getTLVByType(ctOperatingMode);
                if (operatingModeTlv != NULL)
                {
                    handshakeResponse->setLinkState(
                        operatingModeTlv->getOperatingMode() == comAdHoc ? lsAdHoc : lsInfrastructure);
                }
            }
            delete connectRequest;
            stateMachine->data.connecting.connectRequest = NULL;
            stateMachine->state = naConnected;
            break;
        }
        default:
            delete stateMachine->data.connecting.connectRequest;
            stateMachine->data.connecting.connectRequest = NULL;
            stateMachine->state = naConnectionError;
        }
        break;
    }
    case xprTimedOut:
        stateMachine->state = naConnectionError;
        stateMachine->data.connecting.response = creTimeout;
        break;
    default:
        resetState(stateMachine, socket);
        return;
    }
    switch (stateMachine->requestedState)
    {
    case naHandshakeCompleted:
        stateMachine->state = naHandshakeCompleted;
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
        stateMachine->data.handshakeCompleted.beaconRequestSent = false;
        stateMachine->data.handshakeCompleted.sendNextBeaconAt = GetTickCount();
        socket->cancel();
        break;
    }
}

void networkAdapter::processConnected(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    if (stateMachine->requestedState != naNone)
    {
        stateMachine->requestedState = naNone;
        stateMachine->state = naHandshakeCompleted;
        stateMachine->data.handshakeCompleted.beaconRequestSent = false;
        stateMachine->data.handshakeCompleted.sendNextBeaconAt = GetTickCount();
    }
}

void networkAdapter::processXFirmwareUpgradeStartRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    xppCommand *firmwareUpgradeStartRequest = stateMachine->data.firmwareUpgrade.upgradeRequest;
    if (firmwareUpgradeStartRequest == NULL)
    {
        resetState(stateMachine, socket);
        return;
    }
    HANDLE firmwareUpgrade = stateMachine->data.firmwareUpgrade.upgradeRequest->takeFileHandle();
    unsigned long totalBytes = stateMachine->data.firmwareUpgrade.upgradeRequest->getFileSize();
    stateMachine->data.firmwareUpgrade.upgradeRequest = NULL;
    socket->cancel();
    if (!socket->sendCommand(firmwareUpgradeStartRequest, 0, 2000))
    {
        delete firmwareUpgradeStartRequest;
        CloseHandle(firmwareUpgrade);
        resetState(stateMachine, socket);
        return;
    }
    stateMachine->state = naXFirmwareUpgradeStartRequested;
    stateMachine->data.firmwareUpgrade.result = fwupgUnknown;
    stateMachine->data.firmwareUpgrade.firmwareUpgrade = firmwareUpgrade;
    stateMachine->data.firmwareUpgrade.totalBytes = totalBytes;
    stateMachine->data.firmwareUpgrade.totalSentBytes = 0;
}

void networkAdapter::processXFirmwareUpgradeStartRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    const xppCommand *reply;
    switch (socket->pollReply(&reply))
    {
    case xprPending:
        break;
    case xprOk: {
        if (reply == NULL)
        {
            stateMachine->data.firmwareUpgrade.result = fwupgInternalError;
            goto na_fwupg_start_err;
        }
        const xppFirmwareUpgradeStartResponse *firmwareUpgradeStartResponse =
            reply->as<xppFirmwareUpgradeStartResponse>();
        if (firmwareUpgradeStartResponse == NULL)
        {
            delete reply;
            stateMachine->data.firmwareUpgrade.result = fwupgInternalError;
            goto na_fwupg_start_err;
        }
        xppFirmwareUpgradeResult result = firmwareUpgradeStartResponse->result();
        delete reply;
        if (result == fwupgOk)
        {
            stateMachine->state = naXFirmwareUpgradeChunkRequest;
            return;
        }
        stateMachine->data.firmwareUpgrade.result = result;
        goto na_fwupg_start_err;
    }
    default:
        stateMachine->data.firmwareUpgrade.result = fwupgInternalError;
    na_fwupg_start_err:
        stateMachine->state = naXFirmwareUpgradeFinished;
        CloseHandle(stateMachine->data.firmwareUpgrade.firmwareUpgrade);
        stateMachine->data.firmwareUpgrade.firmwareUpgrade = NULL;
    }
    switch (stateMachine->requestedState)
    {
    case naHandshakeCompleted: {
        if (stateMachine->data.firmwareUpgrade.firmwareUpgrade != NULL)
        {
            CloseHandle(stateMachine->data.firmwareUpgrade.firmwareUpgrade);
            stateMachine->data.firmwareUpgrade.firmwareUpgrade = NULL;
        }
        stateMachine->state = naHandshakeCompleted;
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
        stateMachine->data.handshakeCompleted.beaconRequestSent = false;
        stateMachine->data.handshakeCompleted.sendNextBeaconAt = GetTickCount();
        socket->cancel();
        break;
    }
    }
}

void networkAdapter::processXFirmwareUpgradeChunkRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    HANDLE firmwareBin = stateMachine->data.firmwareUpgrade.firmwareUpgrade;
    if (firmwareBin == NULL)
    {
        stateMachine->data.firmwareUpgrade.result = fwupgInternalError;
        goto na_fwupg_chunk_err;
    }
    xppFirmwareUpgradeChunkRequest *firmwareUpgradeChunkRequest = new xppFirmwareUpgradeChunkRequest(
        socket->getXNAddr(), stateMachine->authenticatedAdapter->getSender(), firmwareBin);
    if (firmwareUpgradeChunkRequest == NULL)
    {
        stateMachine->data.firmwareUpgrade.result = fwupgInternalError;
        goto na_fwupg_chunk_err;
    }
    unsigned long sentBytes = firmwareUpgradeChunkRequest->getSentBytes();
    if (sentBytes == 0)
    {
        delete firmwareUpgradeChunkRequest;
        stateMachine->data.firmwareUpgrade.result = fwupgInternalError;
        goto na_fwupg_chunk_err;
    }
    socket->cancel();
    if (!socket->sendCommand(firmwareUpgradeChunkRequest, 0, 5000))
    {
        delete firmwareUpgradeChunkRequest;
        stateMachine->data.firmwareUpgrade.result = fwupgInternalError;
        goto na_fwupg_chunk_err;
    }
    stateMachine->data.firmwareUpgrade.totalSentBytes += sentBytes;
    stateMachine->state = naXFirmwareUpgradeChunkRequested;
    return;
na_fwupg_chunk_err:
    stateMachine->state = naXFirmwareUpgradeFinished;
    CloseHandle(stateMachine->data.firmwareUpgrade.firmwareUpgrade);
    stateMachine->data.firmwareUpgrade.firmwareUpgrade = NULL;
}

void networkAdapter::processXFirmwareUpgradeChunkRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    const xppCommand *reply;
    switch (socket->pollReply(&reply))
    {
    case xprPending:
        break;
    case xprOk: {
        if (reply == NULL)
        {
            stateMachine->data.firmwareUpgrade.result = fwupgInternalError;
            goto na_fwupg_chunk_rsp_err;
        }
        const xppFirmwareUpgradeChunkResponse *firmwareUpgradeChunkResponse =
            reply->as<xppFirmwareUpgradeChunkResponse>();
        if (firmwareUpgradeChunkResponse == NULL)
        {
            delete reply;
            stateMachine->data.firmwareUpgrade.result = fwupgInternalError;
            goto na_fwupg_chunk_rsp_err;
        }
        xppFirmwareUpgradeResult result = firmwareUpgradeChunkResponse->result();
        delete reply;
        if (result == fwupgOk)
        {
            if (stateMachine->data.firmwareUpgrade.totalBytes == stateMachine->data.firmwareUpgrade.totalSentBytes)
            {
                stateMachine->state = naXFirmwareUpgradeFinishRequest;
            }
            else
            {
                stateMachine->state = naXFirmwareUpgradeChunkRequest;
            }
            return;
        }
        stateMachine->data.firmwareUpgrade.result = result;
        goto na_fwupg_chunk_rsp_err;
    }
    default:
        stateMachine->data.firmwareUpgrade.result = fwupgInternalError;
    na_fwupg_chunk_rsp_err:
        stateMachine->state = naXFirmwareUpgradeFinished;
        CloseHandle(stateMachine->data.firmwareUpgrade.firmwareUpgrade);
        stateMachine->data.firmwareUpgrade.firmwareUpgrade = NULL;
    }
    switch (stateMachine->requestedState)
    {
    case naHandshakeCompleted: {
        if (stateMachine->data.firmwareUpgrade.firmwareUpgrade != NULL)
        {
            CloseHandle(stateMachine->data.firmwareUpgrade.firmwareUpgrade);
            stateMachine->data.firmwareUpgrade.firmwareUpgrade = NULL;
        }
        stateMachine->state = naHandshakeCompleted;
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
        stateMachine->data.handshakeCompleted.beaconRequestSent = false;
        stateMachine->data.handshakeCompleted.sendNextBeaconAt = GetTickCount();
        socket->cancel();
        break;
    }
    }
}

void networkAdapter::processXFirmwareUpgradeFinishRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    CloseHandle(stateMachine->data.firmwareUpgrade.firmwareUpgrade);
    stateMachine->data.firmwareUpgrade.firmwareUpgrade = NULL;
    xppFirmwareUpgradeCommitRequest *firmwareUpgradeCommitRequest =
        new xppFirmwareUpgradeCommitRequest(socket->getXNAddr(), stateMachine->authenticatedAdapter->getSender());
    if (firmwareUpgradeCommitRequest == NULL)
    {
        stateMachine->data.firmwareUpgrade.result = fwupgInternalError;
        goto na_fwupg_finish_err;
    }
    socket->cancel();
    if (!socket->sendCommand(firmwareUpgradeCommitRequest, 0,
                             15000)) // give plenty of time for the router to verify the .bin
    {
        delete firmwareUpgradeCommitRequest;
        stateMachine->data.firmwareUpgrade.result = fwupgInternalError;
        goto na_fwupg_finish_err;
    }
    stateMachine->state = naXFirmwareUpgradeFinishRequested;
    return;
na_fwupg_finish_err:
    stateMachine->state = naXFirmwareUpgradeFinished;
}

void networkAdapter::processXFirmwareUpgradeFinishRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    const xppCommand *reply;
    switch (socket->pollReply(&reply))
    {
    case xprPending:
        break;
    case xprOk: {
        if (reply == NULL)
        {
            goto na_fwupg_finish_rsp_err;
        }
        const xppFirmwareUpgradeCommitResponse *firmwareUpgradeCommitResponse =
            reply->as<xppFirmwareUpgradeCommitResponse>();
        if (firmwareUpgradeCommitResponse == NULL)
        {
            delete reply;
            goto na_fwupg_finish_rsp_err;
        }
        xppFirmwareUpgradeResult result = firmwareUpgradeCommitResponse->result();
        delete reply;
        stateMachine->state = naXFirmwareUpgradeFinished;
        stateMachine->data.firmwareUpgrade.result = result;
        break;
    }
    default:
    na_fwupg_finish_rsp_err:
        stateMachine->state = naXFirmwareUpgradeFinished;
        stateMachine->data.firmwareUpgrade.result = fwupgInternalError;
    }
    switch (stateMachine->requestedState)
    {
    case naHandshakeCompleted: {
        stateMachine->state = naHandshakeCompleted;
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
        stateMachine->data.handshakeCompleted.beaconRequestSent = false;
        stateMachine->data.handshakeCompleted.sendNextBeaconAt = GetTickCount();
        socket->cancel();
        break;
    }
    }
}

void networkAdapter::processXFirmwareUpgradeFinished(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    switch (stateMachine->requestedState)
    {
    case naHandshakeCompleted: {
        stateMachine->state = naHandshakeCompleted;
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
        stateMachine->data.handshakeCompleted.beaconRequestSent = false;
        stateMachine->data.handshakeCompleted.sendNextBeaconAt = GetTickCount();
        break;
    }
    }
}

void networkAdapter::processXRebootRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    xppCommand *rebootRequest =
        new xppRebootRequest(socket->getXNAddr(), stateMachine->authenticatedAdapter->getSender());
    socket->cancel();
    if (!socket->sendCommand(rebootRequest, 0, 2000))
    {
        delete rebootRequest;
        resetState(stateMachine, socket);
        return;
    }
    stateMachine->state = naXRebootRequested;
    stateMachine->data.routerRebooting.resetStateAt = -1;
}

void networkAdapter::processXFactoryResetRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    xppCommand *resetRequest =
        new xppResetRequest(socket->getXNAddr(), stateMachine->authenticatedAdapter->getSender());
    socket->cancel();
    if (!socket->sendCommand(resetRequest, 0, 2000))
    {
        delete resetRequest;
        resetState(stateMachine, socket);
        return;
    }
    stateMachine->state = naXFactoryResetRequested;
    stateMachine->data.routerRebooting.resetStateAt = -1;
}

void networkAdapter::processXRebootRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    if (stateMachine->data.routerRebooting.resetStateAt == -1)
    {
        const xppCommand *reply = NULL;
        switch (socket->pollReply(&reply))
        {
        case xprPending:
            break;
        case xprTimedOut: // this is allowed to time out
        case xprOk:
            delete reply;
            stateMachine->data.routerRebooting.resetStateAt = GetTickCount() + 10000;
            break;
        default:
            resetState(stateMachine, socket);
            return;
        }
        return;
    }
    else if (GetTickCount() > stateMachine->data.routerRebooting.resetStateAt)
    {
        resetState(stateMachine, socket);
        return;
    }
}

#define NUM_QUERIED_SETTINGS 2

void networkAdapter::processXSettingsRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    xppSettingType settings[NUM_QUERIED_SETTINGS] = {stXDKCompatibility, stQosRate};

    xppCommand *settingsRequest = new xppSettingsRequest(
        socket->getXNAddr(), stateMachine->authenticatedAdapter->getSender(), settings, NUM_QUERIED_SETTINGS);
    socket->cancel();
    if (!socket->sendCommand(settingsRequest, 0, 1000))
    {
        delete settingsRequest;
        resetState(stateMachine, socket);
        return;
    }
    stateMachine->state = naXSettingsRequested;
    stateMachine->data.settings.settings = NULL;
}

void networkAdapter::processXSettingsRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    const xppCommand *reply;
    switch (socket->pollReply(&reply))
    {
    case xprPending:
        break;
    case xprOk: {
        if (reply == NULL)
        {
            goto na_stg_req_rsp_err;
        }
        const xppSettingsResponse *settingsResponse = reply->as<xppSettingsResponse>();
        if (settingsResponse == NULL)
        {
            delete reply;
            goto na_stg_req_rsp_err;
        }
        stateMachine->state = naXSettings;
        stateMachine->data.settings.settings = (xppSettingsResponse *)settingsResponse;
        break;
    }
    default:
    na_stg_req_rsp_err:
        resetState(stateMachine, socket);
        return;
    }
}

void networkAdapter::processXSettings(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    switch (stateMachine->requestedState)
    {
    case naHandshakeCompleted:
        delete stateMachine->data.settings.settings;
        stateMachine->data.settings.settings = NULL;
        stateMachine->state = naHandshakeCompleted;
        stateMachine->requestedState = naNone;
        delete stateMachine->requestedStateAttachment;
        stateMachine->requestedStateAttachment = NULL;
        stateMachine->data.handshakeCompleted.beaconRequestSent = false;
        stateMachine->data.handshakeCompleted.sendNextBeaconAt = GetTickCount();
        socket->cancel();
        break;
    case naXSettingsUpdateRequest:
        if (stateMachine->requestedStateAttachment == NULL)
        {
            stateMachine->requestedState = naXSettings;
            return;
        }
        stateMachine->state = naXSettingsUpdateRequest;
        break;
    }
}

void networkAdapter::processXSettingsUpdateRequest(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    xppCommand *settingsUpdateRequest = (xppCommand *)stateMachine->requestedStateAttachment;
    stateMachine->requestedStateAttachment = NULL;
    socket->cancel();
    if (!socket->sendCommand(settingsUpdateRequest, 0, 1000))
    {
        delete settingsUpdateRequest;
        resetState(stateMachine, socket);
        return;
    }
    stateMachine->state = naXSettingsUpdateRequested;
}

void networkAdapter::processXSettingsUpdateRequested(networkAdapterStateMachine *stateMachine, xppSocket *socket)
{
    const xppCommand *reply;
    switch (socket->pollReply(&reply))
    {
    case xprPending:
        break;
    case xprOk: {
        if (reply == NULL)
        {
            goto na_ustg_req_rsp_error;
        }
        const xppSettingsUpdateResponse *settingsUpdateResponse = reply->as<xppSettingsUpdateResponse>();
        if (settingsUpdateResponse == NULL)
        {
            delete reply;
            goto na_ustg_req_rsp_error;
        }
        stateMachine->state = naXSettings;
        xppSettingsResponse *localValues = stateMachine->data.settings.settings;
        for (unsigned char i = 0; i < settingsUpdateResponse->getNumTlvs(); i++)
        {
            const xppSettingsTLV *newValue = settingsUpdateResponse->getTLV(i);
            for (unsigned char j = 0; j < localValues->getNumTlvs(); j++)
            {
                xppSettingsTLV *localValue = (xppSettingsTLV *)localValues->getTLV(j);
                if (newValue->type() == localValue->type())
                {
                    localValue->copyFrom(newValue);
                }
            }
        }
        delete settingsUpdateResponse;
        break;
    }
    default:
    na_ustg_req_rsp_error:
        // just keep the ui as is if failed
        stateMachine->state = naXSettings;
    }
}

DWORD WINAPI networkAdapter::process(void *param)
{
    networkAdapterStateMachine *stateMachine = (networkAdapterStateMachine *)param;
    xppSocket *socket = xppSocket::acquire();
    memset(&stateMachine->data, 0x00, sizeof(stateMachine->data));
    for (;;)
    {
        EnterCriticalSection(&stateMachine->mutex);
        ASSERT(stateMachine->state != naNone); // cant be none, ever
        if (stateMachine->requestedState == naTerminate)
        {
            delete stateMachine->authenticatedAdapter;
            stateMachine->authenticatedAdapter = NULL;
            delete stateMachine->lastBeacon;
            stateMachine->lastBeacon = NULL;
            delete stateMachine->requestedStateAttachment;
            stateMachine->requestedStateAttachment = NULL;
            switch (stateMachine->state)
            {
            case naDetails:
                delete stateMachine->data.details.adapterInfo;
                stateMachine->data.details.adapterInfo = NULL;
                break;
            case naNetworkList:
                delete stateMachine->data.networkList.list;
                stateMachine->data.networkList.list = NULL;
                break;
            case naConnectRequest:
                delete stateMachine->data.connecting.connectRequest;
                stateMachine->data.connecting.connectRequest = NULL;
                break;
            case naXFirmwareUpgradeStartRequest:
                delete stateMachine->data.firmwareUpgrade.upgradeRequest;
                stateMachine->data.firmwareUpgrade.upgradeRequest = NULL;
                break;
            case naXFirmwareUpgradeStartRequested:
            case naXFirmwareUpgradeChunkRequest:
            case naXFirmwareUpgradeChunkRequested:
            case naXFirmwareUpgradeFinishRequest:
            case naXFirmwareUpgradeFinishRequested:
            case naXFirmwareUpgradeFinished:
                if (stateMachine->data.firmwareUpgrade.firmwareUpgrade != NULL)
                {
                    CloseHandle(stateMachine->data.firmwareUpgrade.firmwareUpgrade);
                    stateMachine->data.firmwareUpgrade.firmwareUpgrade = NULL;
                }
                break;
            }
            socket->cancel();
            break;
        }
        switch (stateMachine->state)
        {
        case naHandshake:
            processHandshake(stateMachine, socket);
            break;
        case naHandshaking:
            processHandshaking(stateMachine, socket);
            break;
        case naHandshakeCompleted:
            processHandshakeCompleted(stateMachine, socket);
            break;
        case naDetailsRequest:
            processDetailsRequest(stateMachine, socket);
            break;
        case naDetailsRequested:
            processDetailsRequested(stateMachine, socket);
            break;
        case naDetails:
            processDetails(stateMachine, socket);
            break;
        case naNetworkListRequest:
            processNetworkListRequest(stateMachine, socket);
            break;
        case naNetworkListRequested:
            processNetworkListRequested(stateMachine, socket);
            break;
        case naNetworkList:
            processNetworkList(stateMachine, socket);
            break;
        case naConnectRequest:
            processConnectRequest(stateMachine, socket);
            break;
        case naConnectRequested:
            processConnectRequested(stateMachine, socket);
            break;
        case naConnected:
        case naConnectionError:
            processConnected(stateMachine, socket);
            break;
        case naXFirmwareUpgradeStartRequest:
            processXFirmwareUpgradeStartRequest(stateMachine, socket);
            break;
        case naXFirmwareUpgradeStartRequested:
            processXFirmwareUpgradeStartRequested(stateMachine, socket);
            break;
        case naXFirmwareUpgradeChunkRequest:
            processXFirmwareUpgradeChunkRequest(stateMachine, socket);
            break;
        case naXFirmwareUpgradeChunkRequested:
            processXFirmwareUpgradeChunkRequested(stateMachine, socket);
            break;
        case naXFirmwareUpgradeFinishRequest:
            processXFirmwareUpgradeFinishRequest(stateMachine, socket);
            break;
        case naXFirmwareUpgradeFinishRequested:
            processXFirmwareUpgradeFinishRequested(stateMachine, socket);
            break;
        case naXFirmwareUpgradeFinished:
            processXFirmwareUpgradeFinished(stateMachine, socket);
            break;
        case naXRebootRequest:
            processXRebootRequest(stateMachine, socket);
            break;
        case naXFactoryResetRequest:
            processXFactoryResetRequest(stateMachine, socket);
            break;
        case naXRebootRequested:
        case naXFactoryResetRequested:
            processXRebootRequested(stateMachine, socket);
            break;
        case naXSettingsRequest:
            processXSettingsRequest(stateMachine, socket);
            break;
        case naXSettingsRequested:
            processXSettingsRequested(stateMachine, socket);
            break;
        case naXSettings:
            processXSettings(stateMachine, socket);
            break;
        case naXSettingsUpdateRequest:
            processXSettingsUpdateRequest(stateMachine, socket);
            break;
        case naXSettingsUpdateRequested:
            processXSettingsUpdateRequested(stateMachine, socket);
            break;
        }
        LeaveCriticalSection(&stateMachine->mutex);
        Sleep(1);
    }
    LeaveCriticalSection(&stateMachine->mutex);
    socket->release();
    return 0;
}