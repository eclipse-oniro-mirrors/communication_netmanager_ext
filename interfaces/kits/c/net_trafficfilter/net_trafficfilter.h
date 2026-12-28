/*
 * Copyright (C) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/**
 * @addtogroup TrafficFilter
 * @{
 *
 * @brief Defines the APIs for traffic filtering.
 *
 * @since 26.0.0
 */

/**
 * @file net_trafficfilter.h
 * @brief Defines the APIs for traffic filtering.
 *
 * @library libnet_trafficfilter.so
 * @kit NetworkKit
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @syscap SystemCapability.Communication.NetManager.NetFirewall
 * @since 26.0.0
 */

#ifndef NET_TRAFFICFILTER_H
#define NET_TRAFFICFILTER_H

#include "net_trafficfilter_type.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Creates a packet controller instance.
 * Creates a packet controller for intercepting and filtering network packets
 * Resource Management: This instance occupies system resources.
 * You must call {@link OH_TrafficFilter_DestroyPacketController} to release resources.
 * If this function fails, no valid controller is returned.
 * 
 * @param group_id Filter chain identifier.
 *                  This is the logical grouping ID within the application.
 *                  Multiple controllers within the same application can use different group_id.
 *                  The same group_id from different applications will be automatically isolated.
 * @param priority Priority (determines execution order between different group_id chain, smaller number executes first)
 * @param config Configuration parameters (can be NULL to use default configuration)
 * @param controller Output parameter, <ul><li>the packet controller handle on success.
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_GROUP_ID_IN_USE} when group_id already exists.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if priority is invalid.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_NFQUEUE_ERROR} if NFQueue initialization fails.</li></ul>
 *
 * @release TrafficFilter/OH_TrafficFilter_DestroyPacketController {controller}
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_CreatePacketController(
    uint32_t group_id,
    uint32_t priority,
    const OH_TrafficFilter_Config* config,
    OH_TrafficFilter_PacketController** controller
);

/**
 * @brief Destroys a packet controller instance.
 * Destroys the controller and releases related resources, including rules and callbacks.
 * After calling this function, the handle is invalid. Do not use it again.
 *
 * @param controller OH_TrafficFilter_PacketController handle
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if controller is NULL.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_NOT_FOUND} if the specified controller handle is not found.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_DestroyPacketController(OH_TrafficFilter_PacketController* controller);

/**
 * @brief Register a packet callback function.
 * Register a callback function to handle intercepted packets.
 * The callback will be triggered when packets match the filter rule.
 *
 * @note To release the callback, you need to call {@link OH_TrafficFilter_UnregisterPacketCallback}.
 * @param controller OH_TrafficFilter_PacketController handle
 * @param callback Callback function pointer. Cannot be NULL.
 * @param user_data User data (will be passed back in callback).
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if controller or callback is NULL.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_RegisterPacketCallback(
    OH_TrafficFilter_PacketController* controller,
    OH_TrafficFilter_PacketCallback callback,
    void* user_data
);

/**
 * @brief Unregister a packet callback function.
 * Unregister the current packet callback function.
 * After calling this, no more packets will be delivered to the callback.
 *
 * @param controller OH_TrafficFilter_PacketController handle
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if controller is NULL.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_UnregisterPacketCallback(OH_TrafficFilter_PacketController* controller);

/**
 * @brief Set packet filter rule
 * Add a packet filter rule to controller chain.
 * only packets matching the rule will be intercepted and sent to callback function.
 * @note Logical relationship:
 *     - Conditions within a single OH_TrafficFilter_FilterRule structure are combined with logical AND.
 *     - Multiple rules added to the same OH_TrafficFilter_PacketController are combined with logical OR.
 *     To clear filter rules, you need to call {@link OH_TrafficFilter_ClearPacketRule}.
 * @param controller OH_TrafficFilter_PacketController handle
 * @param rule Filter rule. Cannot be NULL.
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if controller or rule is NULL.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_TOO_MANY_RULES} if too many rules added.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_AddPacketRule(
    OH_TrafficFilter_PacketController* controller,
    const OH_TrafficFilter_FilterRule* rule
);

/**
 * @brief Clear packet filter rule
 * Clear all packet filter rules in controller.
 *
 * @param controller OH_TrafficFilter_PacketController handle
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if controller is NULL.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_ClearPacketRule(OH_TrafficFilter_PacketController* controller);

/**
 * @brief Creates a traffic redirection instance
 * Creates a traffic redirection instance for transparent TCP traffic redirection to proxy server
 * Resource Management: You must call {@link OH_TrafficFilter_DestroyRedirector} to release resources.
 * If this function fails, no valid redirector is returned.
 *
 * @param group_id Redirection chain identifier.
 *     This is the logical grouping ID within the application.
 *     Multiple redirectors within the same application can use different group_id.
 *     The same group_id from different applications will be automatically isolated.
 *     The valid range is [{@link OH_TRAFFICFILTER_MIN_GROUP_ID}, {@link OH_TRAFFICFILTER_MAX_GROUP_ID}],
 *     including both boundaries. If group_id is outside this range, this function returns
 *     {@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM}.
 * @param priority Priority.
 *     Determines execution order between different group_id chains. A smaller number executes first.
 *     Note: Redirector priority is higher than packet filter priority.
 *     The valid range is [{@link OH_TRAFFICFILTER_MIN_PRIORITY}, {@link OH_TRAFFICFILTER_MAX_PRIORITY}],
 *     including both boundaries. If priority is outside this range, this function returns
 *     {@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM}.
 *
 * @param redirector Output parameter, the redirection handle on success.
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_GROUP_ID_IN_USE} when group_id already exists.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if priority is invalid.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_NFQUEUE_ERROR} if NFQueue initialization fails.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_TPROXY_ERROR} if TPROXY resource recovery fails.</li></ul>
 *
 * @release TrafficFilter/OH_TrafficFilter_DestroyRedirector {redirector}
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.0.0
 */
int32_t OH_TrafficFilter_CreateRedirector(
    uint32_t group_id,
    uint32_t priority,
    OH_TrafficFilter_Redirector** redirector
);

/**
 * @brief Destroys a traffic redirection instance.
 * Destroys the redirection instance and releases related resources, including rules.
 * The handle becomes invalid after this call.
 *
 * @param redirector OH_TrafficFilter_Redirector handle
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if redirector is NULL.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_NOT_FOUND} if the specified redirector handle is not found.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.0.0
 */
int32_t OH_TrafficFilter_DestroyRedirector(OH_TrafficFilter_Redirector* redirector);

/**
 * @brief Adds a redirection rule
 * Adds a TCP traffic redirection rule to redirect matched traffic to specified proxy server
 * To clear redirect rules, you need to call {@link OH_TrafficFilter_ClearRedirectRule}.
 *
 * @param redirector OH_TrafficFilter_Redirector handle
 * @param rule Redirection rule. Cannot be NULL.
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if redirector or rule is NULL.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_TOO_MANY_RULES} if too many rules added.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_TPROXY_ERROR} if UDP TPROXY resource allocation,
 *         policy routing, or rule installation fails.</li></ul>

 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.0.0
 */
int32_t OH_TrafficFilter_AddRedirectRule(
    OH_TrafficFilter_Redirector* redirector,
    const OH_TrafficFilter_RedirectRule* rule
);

/**
 * @brief Clear all redirection rule
 *
 * @param redirector OH_TrafficFilter_Redirector handle
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if redirector is NULL.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.0.0
 */
int32_t OH_TrafficFilter_ClearRedirectRule(OH_TrafficFilter_Redirector* redirector);

/**
 * @brief Gets the UDP transparent listening socket fd of a redirector
 *
 * Gets the UDP transparent listening socket fd of a redirector.
 * The listening socket is created lazily when the first UDP rule is added successfully.
 * The returned fd is a duplicate of the redirector's transparent socket. The caller owns the returned
 * fd and must close() it when no longer needed. Destroying the redirector closes its own socket fd,
 * but does not close the returned duplicate.
 * The returned fd can be used with recvmsg() to receive redirected UDP packets. The original
 * destination address is carried in the IP_ORIGDSTADDR / IPV6_ORIGDSTADDR control message.
 *
 * @param redirector [in] OH_TrafficFilter_Redirector handle. Cannot be NULL.
 * @param fd [out] Output parameter, the transparent socket fd (<0 means failure). Cannot be NULL.
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied or the redirector
 *         does not belong to the caller.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if redirector or fd is NULL.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_NOT_FOUND} if the redirector handle is not found.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_TPROXY_ERROR} if no UDP rule has been added, the
 *         transparent socket fd cannot be duplicated, or the service is unavailable.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_GetTproxyFd(OH_TrafficFilter_Redirector* redirector, int32_t* fd);

/**
 * @brief Adds a UDP TPROXY redirection rule
 *
 * Adds a UDP TPROXY redirection rule. Matching UDP packets are transparently redirected
 * to the redirector's local listening socket. After the rule is added successfully, use
 * {@link OH_TrafficFilter_GetTproxyFd} to obtain the transparent listening socket fd and
 * receive the redirected packets. To delete a rule, call {@link OH_TrafficFilter_ClearRedirectRule}.
 *
 * @param redirector [in] OH_TrafficFilter_Redirector handle. Cannot be NULL.
 * @param rule [in] Pointer to the UDP TPROXY redirection rule described by
 *     {@link OH_TrafficFilter_UdpTproxyRule}. Cannot be NULL.
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if redirector or rule is NULL, or the
 *         rule parameters are invalid.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_TOO_MANY_RULES} if too many rules are added.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_TPROXY_ERROR} if TPROXY resource allocation or rule
 *         installation fails, or the service is unavailable.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_AddUdpTproxyRule(
    OH_TrafficFilter_Redirector* redirector,
    const OH_TrafficFilter_UdpTproxyRule* rule
);

/**
 * @brief Queries corresponding process information based on connection information
 *
 * Queries corresponding process information based on five-tuple information
 *
 * @param connection_info Input connection information
 * @param process_info Output process information
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if input parameters are invalid.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_NOT_FOUND} if process not found.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.0.0
 */
int32_t OH_TrafficFilter_QueryProcess(
    const OH_TrafficFilter_ConnectionInfo* connection_info,
    OH_TrafficFilter_ProcessInfo* process_info
);

/**
 * @brief Creates a capture session.
 *
 * Resource management: the session occupies one of the system ring buffer slots (the current
 * version has a system-wide limit of 5 sessions and a per-user limit of 2 concurrent sessions).
 * {@link OH_TrafficFilter_DestroyCaptureSession} must be called to release resources; the
 * session does not expire automatically and occupies its slot until it is destroyed. After the
 * application exits, the system reclaims it.
 * If this function fails, no valid session is returned.
 *
 * @param config [in] Configuration parameters. Cannot be NULL.
 * @param session [out] Output parameter, the capture session handle on success.
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if config or session is NULL, or a
 *     config field is invalid (for example, an illegal direction or protocol value).</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_CAPTURE_SESSION_EXISTS} if the calling application
 *     already has a capture session with the same session key.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_CAPTURE_SESSION_LIMIT} if the system-wide session
 *     limit (5) or the per-user session limit (2) has been reached.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR} if the capture service encounters an
 *     internal error (service unavailable, IPC failure, or resource allocation failure).</li></ul>
 *
 * @release TrafficFilter/OH_TrafficFilter_DestroyCaptureSession {session}
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_CreateCaptureSession(
    const OH_TrafficFilter_CaptureConfig* config,
    OH_TrafficFilter_CaptureSession** session
);

/**
 * @brief Updates the filter rules of a capture session.
 * Updates the filter conditions of an existing session (UID, direction, protocol, snaplen,
 * source/destination IP, port ranges, and interface index).
 * The session cannot be updated while it is started; call {@link OH_TrafficFilter_StopCapture}
 * first to stop capturing.
 *
 * @param session [in] OH_TrafficFilter_CaptureSession handle
 * @param config [in] New filter configuration. Cannot be NULL.
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if session or config is NULL, or a config
 *     field is invalid.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_NOT_FOUND} if the specified session handle is not found.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR} if the session is started, the call is made
 *     from within the capture callback, or the capture service encounters an internal error.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_UpdateCaptureConfig(
    OH_TrafficFilter_CaptureSession* session,
    const OH_TrafficFilter_CaptureConfig* config
);

/**
 * @brief Registers a callback to receive the capture records of the session.
 * Registers a callback that is triggered each time a capture record is taken from the ring
 * buffer.
 * This function sets up the per-session callback state inside the library and must be completed
 * before {@link OH_TrafficFilter_StartCapture} is called. The callback cannot be changed while
 * the session is started; call {@link OH_TrafficFilter_StopCapture} first to stop capturing.
 * Calling {@link OH_TrafficFilter_UnregisterCaptureCallback} stops the delivery and releases
 * this state.
 *
 * @param session [in] OH_TrafficFilter_CaptureSession handle
 * @param callback [in] Callback triggered for each captured record. Cannot be NULL.
 * @param userData [in] User data passed back to the callback. It is held by the caller and must
 * be kept valid until the callback is replaced, unregistered, or the session is destroyed and
 * all corresponding in-flight callbacks have finished. Unregistering the callback and destroying
 * the session wait for an in-flight callback to return (bounded by an internal timeout), so the
 * callback must not block indefinitely or free userData while it is running. After those calls
 * return, the callback is no longer invoked with this userData.
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success; an existing callback is replaced.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if the session or callback is invalid.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR} if the session is started, the call is made
 *     from within the capture callback, or the capture service encounters an internal error.</li></ul>
 *
 * @release TrafficFilter/OH_TrafficFilter_UnregisterCaptureCallback
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_RegisterCaptureCallback(
    OH_TrafficFilter_CaptureSession* session,
    OH_TrafficFilter_CaptureCallback callback,
    void* userData
);

/**
 * @brief Unregisters the capture callback of the session.
 * Unregisters the callback registered by {@link OH_TrafficFilter_RegisterCaptureCallback}.
 * After this call, no more records are delivered to the callback (local backlog records that
 * have not been delivered were already discarded when capturing was stopped). This function
 * waits for an in-flight callback to finish before returning (bounded by an internal timeout),
 * so userData is safe to release after it returns, provided the callback does not block
 * indefinitely.
 * The callback cannot be unregistered while the session is started; call
 * {@link OH_TrafficFilter_StopCapture} first to stop capturing.
 *
 * @param session [in] OH_TrafficFilter_CaptureSession handle
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if the session is invalid.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR} if the session is started, the call is made
 *     from within the capture callback, or the capture service encounters an internal error.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_UnregisterCaptureCallback(OH_TrafficFilter_CaptureSession* session);

/**
 * @brief Starts a capture session.
 *
 * @param session [in] OH_TrafficFilter_CaptureSession handle
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if session is NULL.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_NOT_FOUND} if the specified session handle is not found.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR} if the session has no registered callback,
 *     is already started, the call is made from within the capture callback, or the capture service
 *     encounters an internal error.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_StartCapture(OH_TrafficFilter_CaptureSession* session);

/**
 * @brief Stops a capture session.
 *
 * @param session [in] OH_TrafficFilter_CaptureSession handle
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success. Stopping a session that is already in
 *     the stopped state succeeds and performs no operation.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if session is NULL.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_NOT_FOUND} if the specified session handle is not found.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR} if the session has never been started
 *     (it is still in the created state), the call is made from within the capture callback,
 *     or the capture service encounters an internal error.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_StopCapture(OH_TrafficFilter_CaptureSession* session);

/**
 * @brief Destroys a capture session.
 * Destroys the session: deletes the filter rules, frees the ring buffer slot, and closes the
 * ring buffer. If a callback is registered, this function waits for an in-flight callback to
 * finish before returning (bounded by an internal timeout); the callback must not block
 * indefinitely or free userData while it is running.
 *
 * @param session [in] OH_TrafficFilter_CaptureSession handle
 * @return <ul><li>{@link OH_TRAFFICFILTER_OK} on success.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_PERMISSION_DENIED} if permission is denied.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_INVALID_PARAM} if session is NULL.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_NOT_FOUND} if the specified session handle is not found.</li>
 *     <li>{@link OH_TRAFFICFILTER_ERROR_CAPTURE_ERROR} if the session is started, the call is made
 *     from within the capture callback, or the capture service encounters an internal error.</li></ul>
 *
 * @permission ohos.permission.kernel.TRAFFIC_FILTER
 * @since 26.1.0
 */
int32_t OH_TrafficFilter_DestroyCaptureSession(OH_TrafficFilter_CaptureSession* session);

#ifdef __cplusplus
}
#endif

#endif /* NET_TRAFFICFILTER_H */
/** @} */
