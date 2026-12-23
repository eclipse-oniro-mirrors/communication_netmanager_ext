/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef FIREWALL_DB_HELPER_H
#define FIREWALL_DB_HELPER_H

#include <mutex>
#include <string>

#include "netfirewall_database.h"
#include "netfirewall_common.h"
#include "rdb_common.h"
#include "rdb_errno.h"
#include "rdb_helper.h"
#include "rdb_open_callback.h"
#include "rdb_predicates.h"
#include "rdb_store.h"
#include "result_set.h"
#include "system_ability.h"
#include "value_object.h"

namespace OHOS {
namespace NetManagerStandard {
// The data index of NetFirewallRule
struct NetFirewallRuleInfo {
    int32_t rowCount;
    int32_t ruleIdIndex;
    int32_t ruleNameIndex;
    int32_t ruleDescriptionIndex;
    int32_t ruleDirectionIndex;
    int32_t ruleActionIndex;
    int32_t ruleTypeIndex;
    int32_t isEnabledIndex;
    int32_t appUidIndex;
    int32_t protocolIndex;
    int32_t primaryDnsIndex;
    int32_t standbyDnsIndex;
    int32_t localIpsIndex;
    int32_t remoteIpsIndex;
    int32_t localPortsIndex;
    int32_t remotePortsIndex;
    int32_t domainsIndex;
    int32_t userIdIndex;
    int32_t interfaceIndex;
    int32_t chainIdIndex;
    int32_t priorityIndex;
    int32_t isLogEnabledIndex;
    int32_t ownerAppIdIndex;
};

// Intercept the structure of records in the database
struct NetInterceptRecordInfo {
    int32_t rowCount;
    int32_t idIndex;
    int32_t timeIndex;
    int32_t localIpIndex;
    int32_t remoteIpIndex;
    int32_t localPortIndex;
    int32_t remotePortIndex;
    int32_t protocolIndex;
    int32_t appUidIndex;
    int32_t domainIndex;
    int32_t interfaceIndex;
    int32_t ruleIdIndex;
    int32_t chainIdIndex;
    int32_t actionIndex;
    int32_t ownerAppIdIndex;
};

struct NetFirewallChainTableInfo {
    int32_t rowCount;
    int32_t chainIdIndex;
    int32_t nameIndex;
    int32_t priorityIndex;
    int32_t defaultActionInIndex;
    int32_t defaultActionOutIndex;
    int32_t ownerAppIdIndex;
    int32_t creatorAppIdIndex;
    int32_t authorizedAppIdsIndex;
    int32_t ruleCountIndex;
    int32_t createTimeIndex;
    int32_t usageAppIdsIndex;
};

// save to database @see NetFirewallIpParam
struct DataBaseIp {
    uint8_t family;
    uint8_t type;
    uint8_t mask;
    union {
        struct {
            in_addr startIp;
            in_addr endIp;
        } ipv4;
        struct {
            in6_addr startIp;
            in6_addr endIp;
        } ipv6;
    };
};

// save to database @see NetFirewallPortParam
struct DataBasePort {
    uint16_t startPort;
    uint16_t endPort;
};

class NetFirewallDbHelper : public NoCopyable {
public:
    static NetFirewallDbHelper &GetInstance();

    /**
     * add NetFirewallRule data record
     *
     * @param rule net firewall rule
     * @return Returns 0 success. Otherwise fail
     */
    int32_t AddFirewallRuleRecord(const NetFirewallRule &rule);

    /**
     * Add interception logs
     *
     * @param userId User id
     * @param records intercept records
     * @return Returns 0 success. Otherwise fail
     */
    int32_t AddInterceptRecord(const int32_t userId, std::vector<sptr<InterceptRecord>> &records);

    /**
     * Query enabled rule set
     *
     * @param rules List of rules obtained from query
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryAllUserEnabledFirewallRules(std::vector<NetFirewallRule> &rules,
        NetFirewallRuleType type = NetFirewallRuleType::RULE_ALL);

    /**
     * Query enabled rule set
     *
     * @param userId User id
     * @param appUid The UID of an application or service
     * @param rules List of rules obtained from query
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryEnabledFirewallRules(int32_t userId, int32_t appUid, std::vector<NetFirewallRule> &rules);

    /**
     * Query all rules
     *
     * @param rules List of rules obtained from query
     * @param ownerAppId Rule owner filter, negative ownerAppId means no filter
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryAllFirewallRuleRecord(std::vector<NetFirewallRule> &rules,
        int32_t ownerAppId = FIREWALL_OWNER_QUERY_ALL);

    /**
     * Query firewall rule
     *
     * @param ruleId Rule id
     * @param userId User id
     * @param rules List of rules obtained from query
     * @param ownerAppId Rule owner filter, negative ownerAppId means no filter
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryFirewallRuleRecord(int32_t ruleId, int32_t userId, std::vector<NetFirewallRule> &rules,
        int32_t ownerAppId = FIREWALL_OWNER_QUERY_ALL);

    /**
     * Paging query firewall rules
     *
     * @param userId User id
     * @param requestParam Pagination query input
     * @param info Page data obtained from query
     * @param ownerAppId Rule owner filter, negative ownerAppId means no filter
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryFirewallRule(const int32_t userId, const sptr<RequestParam> &requestParam,
        sptr<FirewallRulePage> &info, int32_t ownerAppId = FIREWALL_OWNER_QUERY_ALL);

    /**
     * Paging query rules of one chain
     *
     * @param chainId Chain id, 0 for the default chain
     * @param requestParam Pagination query input
     * @param info Page data obtained from query
     * @param ownerAppId Rule owner filter, negative ownerAppId means no filter
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryFirewallRuleByChainId(int32_t chainId, const sptr<RequestParam> &requestParam,
        sptr<FirewallRulePage> &info, int32_t ownerAppId = FIREWALL_OWNER_QUERY_ALL);

    /**
     * Paging query interception records
     *
     * @param userId User id
     * @param requestParam Pagination query input
     * @param info Page data obtained from query
     * @param ownerAppId Record owner filter, negative ownerAppId means no filter
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryInterceptRecord(const int32_t userId, const sptr<RequestParam> &requestParam,
        sptr<InterceptRecordPage> &info, int32_t ownerAppId = FIREWALL_OWNER_QUERY_ALL);

    /**
     * Query the number of firewall rules for a specified user
     *
     * @param userId User id
     * @param rowCount Number of queries found
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryFirewallRuleByUserIdCount(const int32_t userId, int64_t &rowCount);

    /**
     * Query the number of all firewall rules
     *
     * @param rowCount Number of queries found
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryFirewallRuleAllCount(int64_t &rowCount);

    /**
     * Query the number of all domain rules
     *
     * @return Number of queries found
     */
    int32_t QueryFirewallRuleAllDomainCount();

    /**
     * Query the number of ambiguous domain names
     *
     * @return Number of queries found
     */
    int32_t QueryFirewallRuleAllFuzzyDomainCount();

    /**
     * Query the number of domain rules by userId
     *
     * @param userId User id
     * @return Number of queries found
     */
    int32_t QueryFirewallRuleDomainByUserIdCount(int32_t userId);

    /**
     * Update firewall rule
     *
     * @param rule firewall ruele
     * @return Returns 0 success. Otherwise fail
     */
    int32_t UpdateFirewallRuleRecord(const NetFirewallRule &rule);

    /**
     * Delete firewall rule
     *
     * @param userId User id
     * @param ruleId Rule id
     * @return Returns 0 success. Otherwise fail
     */
    int32_t DeleteFirewallRuleRecord(int32_t userId, int32_t ruleId);

    /**
     * Delete firewall rule by user id
     *
     * @param userId User id
     * @return Returns 0 success. Otherwise fail
     */
    int32_t DeleteFirewallRuleRecordByUserId(int32_t userId);

    /**
     * Delete firewall rule by app uid
     *
     * @param appUid The UID of an application or service
     * @return Returns 0 success. Otherwise fail
     */
    int32_t DeleteFirewallRuleRecordByAppId(int32_t appUid);

    /**
     * Delete intercept record by user id
     *
     * @param userId User id
     * @return Returns 0 success. Otherwise fail
     */
    int32_t DeleteInterceptRecord(int32_t userId);

    /**
     * Add firewall chain record, the default chain(chainId = 0) is not persisted
     *
     * @param chain Chain configuration
     * @param creatorAppId Creator appId filled by the service, immutable
     * @return Returns 0 success. Otherwise fail
     */
    int32_t AddFirewallChainRecord(const NetFirewallChainConfig &chain,
                                   int32_t creatorAppId = FIREWALL_OWNER_APP_ID_NONE);

    /**
     * Restore firewall chain record, used to roll back a deleted chain
     *
     * @param chain Chain to restore; creatorAppId and createTime are persisted as is
     * @return Returns 0 success. Otherwise fail
     */
    int32_t RestoreFirewallChainRecord(const NetFirewallChainInfo &chain);

    /**
     * Update firewall chain record, creatorAppId and createTime are immutable
     *
     * @param chain Chain configuration merged by the service; an empty name is written explicitly
     * @return Returns 0 success. Otherwise fail
     */
    int32_t UpdateFirewallChainRecord(const NetFirewallChainConfig &chain);

    /**
     * Delete firewall chain record, the default chain(chainId = 0) can not be deleted
     *
     * @param chainId Chain id
     * @return Returns 0 success. Otherwise fail
     */
    int32_t DeleteFirewallChainRecord(int32_t chainId);

    /**
     * Query all chains, the result is sorted by priority and chainId in ascending order.
     * ruleCount and usageAppIds are aggregated from the rule table, while the default chain
     * is synthesized by the service and is not included in the result.
     *
     * @param chains List of chains obtained from query
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryAllFirewallChainInfo(std::vector<NetFirewallChainInfo> &chains);

    /**
     * Does the specified firewall chain exist
     *
     * @param chainId Chain id
     * @param chain Chain configuration obtained from query
     * @return If there is a return to true, otherwise it will be false
     */
    int32_t IsFirewallChainExist(int32_t chainId, NetFirewallChainInfo &chain, bool &exists);

    /**
     * Query the number of rules in the specified chain
     *
     * @param chainId Chain id
     * @param rowCount Number of queries found
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryChainRuleCount(int32_t chainId, int64_t &rowCount);

    /**
     * Query the apps which have really added rules into the specified chain
     *
     * @param chainId Chain id
     * @param appIds Distinct owner appId list, the no owner(-1) rules are excluded
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryChainUsageAppIds(int32_t chainId, std::vector<int32_t> &appIds);

    /**
     * Begin a database transaction for a batch of rule writes.
     *
     * @return Returns 0 success. Otherwise fail
     */
    int32_t BeginTransaction();

    /**
     * Commit the current database transaction.
     *
     * @return Returns 0 success. Otherwise fail
     */
    int32_t CommitTransaction();

    /**
     * Roll back the current database transaction.
     *
     * @return Returns 0 success. Otherwise fail
     */
    int32_t RollBackTransaction();

    /**
     * Query the max ruleId of persisted rules, the source of the allocator restart watermark.
     *
     * @param maxRuleId MAX(ruleId) of the firewallRule table, 0 when the table is empty
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryMaxRuleId(int32_t &maxRuleId);

    /**
     * Query the max ruleId of interception records, guarding the watermark against rollback
     * into historical intercept record ranges after all rules are cleared.
     *
     * @param maxRecordId MAX(ruleId) of the interceptRecord table, 0 when the table is empty
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryMaxInterceptRuleId(int32_t &maxRecordId);

    /**
     * Query the persisted allocation bound of rule ids (exclusive upper bound).
     *
     * @param bound Persisted bound, 0 when the meta row does not exist
     * @return Returns 0 success. Otherwise fail
     */
    int32_t QueryRuleIdBound(int32_t &bound);

    /**
     * Persist the allocation bound of rule ids (exclusive upper bound) as an independent
     * small transaction; the bound must be durable before any id in the new block is issued.
     *
     * @param bound New bound to persist
     * @return Returns 0 success. Otherwise fail
     */
    int32_t SaveRuleIdBound(int32_t bound);

    /**
     * Does the specified firewall rule exist
     *
     * @param oldRule Current existing rules
     * @return If there is a return to true, otherwise it will be false
     */
    bool IsFirewallRuleExist(int32_t ruleId, NetFirewallRule &oldRule);

    /**
     * Does the specified dns rule exist
     *
     * @param oldRule Current existing rules
     * @return If there is a return to true, otherwise it will be false
     */
    bool IsDnsRuleExist(const sptr<NetFirewallRule> &rule);

    /**
     * Query the number of query databases
     *
     * @param outValue Number of queries found
     * @param predicates Matching criteria
     * @return Returns 0 success. Otherwise fail
     */
    int32_t Count(int64_t &outValue, const OHOS::NativeRdb::AbsRdbPredicates &predicates);

    int32_t QuerySql(const std::string &sql);

private:
    NetFirewallDbHelper();
    ~NetFirewallDbHelper();

    // Fill in firewall rule data
    int32_t FillValuesOfFirewallRule(NativeRdb::ValuesBucket &values, const NetFirewallRule &rule);

    int32_t FillRuleTypeValues(NativeRdb::ValuesBucket &values, const NetFirewallRule &rule);

    // Check if data needs to be updated
    int32_t CheckIfNeedUpdateEx(const std::string &tableName, bool &isUpdate, int32_t ruleId, NetFirewallRule &oldRule);

    int32_t QueryFirewallRuleRecord(const NativeRdb::RdbPredicates &rdbPredicates,
        const std::vector<std::string> &columns, std::vector<NetFirewallRule> &rules);

    int32_t DeleteAndNoOtherOperation(const std::string &whereClause, const std::vector<std::string> &whereArgs);

    template <typename T>
    int32_t QueryAndGetResult(const NativeRdb::RdbPredicates &rdbPredicates, const std::vector<std::string> &columns,
        std::vector<T> &rules);

    void GetParamRuleInfoFormResultSet(std::string &columnName, int32_t index, NetFirewallRuleInfo &table);

    int32_t GetResultSetTableInfo(const std::shared_ptr<OHOS::NativeRdb::ResultSet> &resultSet,
        struct NetFirewallRuleInfo &table);

    int32_t GetResultSetTableInfo(const std::shared_ptr<OHOS::NativeRdb::ResultSet> &resultSet,
        NetInterceptRecordInfo &table);

    // Convert query result ResultSet
    int32_t GetResultRightRecordEx(const std::shared_ptr<OHOS::NativeRdb::ResultSet> &resultSet,
        std::vector<NetFirewallRule> &rules);

    int32_t GetResultRightRecordEx(const std::shared_ptr<OHOS::NativeRdb::ResultSet> &resultSet,
        std::vector<InterceptRecord> &rules);

    int32_t GetResultRightRecordEx(const std::shared_ptr<OHOS::NativeRdb::ResultSet> &resultSet,
        std::vector<NetFirewallChainInfo> &chains);

    int32_t AddFirewallRule(NativeRdb::ValuesBucket &values, const NetFirewallRule &rule);

    void GetRuleDataFromResultSet(const std::shared_ptr<OHOS::NativeRdb::ResultSet> &resultSet,
        const NetFirewallRuleInfo &table, NetFirewallRule &info);
    void GetRuleListParamFromResultSet(const std::shared_ptr<OHOS::NativeRdb::ResultSet> &resultSet,
        const NetFirewallRuleInfo &table, NetFirewallRule &info);
    void GetInterceptRecordFromResultSet(const std::shared_ptr<OHOS::NativeRdb::ResultSet> &resultSet,
        const NetInterceptRecordInfo &table, InterceptRecord &info);

    int32_t FillValuesOfFirewallChain(NativeRdb::ValuesBucket &values, const NetFirewallChainConfig &chain,
        int32_t creatorAppId, int64_t createTime);

    int32_t GetResultSetTableInfo(const std::shared_ptr<OHOS::NativeRdb::ResultSet> &resultSet,
        NetFirewallChainTableInfo &table);
    int32_t GetChainDataFromResultSet(const std::shared_ptr<OHOS::NativeRdb::ResultSet> &resultSet,
        const NetFirewallChainTableInfo &table, NetFirewallChainInfo &info);
    int32_t QueryChainUsageAppIdsInner(int32_t chainId, std::vector<int32_t> &appIds);

    static bool DomainListToBlob(const std::vector<NetFirewallDomainParam> &vec, std::vector<uint8_t> &blob,
        uint32_t &fuzzyNum);
    static bool BlobToDomainList(const std::vector<uint8_t> &blob, std::vector<NetFirewallDomainParam> &vec);
    template <typename T> static void ListToBlob(const std::vector<T> &vec, std::vector<uint8_t> &blob);
    template <typename T> static void BlobToList(const std::vector<uint8_t> &blob, std::vector<T> &vec);

    void FirewallIpToDbIp(const std::vector<NetFirewallIpParam> &ips, std::vector<DataBaseIp> &dbips);
    void DbIpToFirewallIp(const std::vector<DataBaseIp> &dbips, std::vector<NetFirewallIpParam> &ips);
    void FirewallPortToDbPort(const std::vector<NetFirewallPortParam> &ports, std::vector<DataBasePort> &dbports);
    void DbPortToFirewallPort(const std::vector<DataBasePort> &dbports, std::vector<NetFirewallPortParam> &ports);

    bool QueryWatermarkInt(const std::string &sql, int32_t &value);
private:
    static std::shared_ptr<NetFirewallDbHelper> instance_;
    std::recursive_mutex databaseMutex_;
    // Keeps databaseMutex_ held from BeginTransaction() until Commit/RollBack so no other
    // database path can join the active RdbStore transaction on this thread or another.
    std::unique_lock<std::recursive_mutex> transactionLock_;
    std::shared_ptr<NetFirewallDataBase> firewallDatabase_;
};
} // namespace NetManagerStandard
} // namespace OHOS

#endif // FIREWALL_DB_HELPER_H