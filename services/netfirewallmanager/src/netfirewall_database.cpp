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

#include <filesystem>
#include <system_error>
#include <vector>

#include "netmgr_ext_log_wrapper.h"
#include "netfirewall_database.h"

using namespace OHOS::NativeRdb;

namespace {
constexpr int32_t COLUMN_NAME_INDEX = 1;

struct ColumnDefinition {
    const char *name;
    const char *type;
};

bool IsColumnExist(OHOS::NativeRdb::RdbStore &store, const std::string &tableName,
    const std::string &columnName, bool &exist)
{
    std::string checkSql = "PRAGMA table_info(" + tableName + ")";
    auto resultSet = store.QuerySql(checkSql);
    if (resultSet == nullptr) {
        NETMGR_EXT_LOG_E("query column info of %{public}s failed", tableName.c_str());
        return false;
    }
    exist = false;
    bool success = true;
    if (resultSet->GoToFirstRow() == OHOS::NativeRdb::E_OK) {
        do {
            std::string name;
            if (resultSet->GetString(COLUMN_NAME_INDEX, name) != OHOS::NativeRdb::E_OK) {
                NETMGR_EXT_LOG_E("read column name of %{public}s failed", tableName.c_str());
                success = false;
                break;
            }
            if (name == columnName) {
                exist = true;
                break;
            }
        } while (resultSet->GoToNextRow() == OHOS::NativeRdb::E_OK);
    }
    resultSet->Close();
    return success;
}

int32_t AddColumnIfNotExist(OHOS::NativeRdb::RdbStore &store, const std::string &tableName,
    const std::string &columnName, const std::string &columnType)
{
    bool exist = false;
    if (!IsColumnExist(store, tableName, columnName, exist)) {
        NETMGR_EXT_LOG_E("check column %{public}s of %{public}s failed", columnName.c_str(), tableName.c_str());
        return OHOS::NativeRdb::E_ERROR;
    }
    if (exist) {
        NETMGR_EXT_LOG_I("column %{public}s of %{public}s exists", columnName.c_str(), tableName.c_str());
        return OHOS::NativeRdb::E_OK;
    }
    std::string alterSql = "ALTER TABLE " + tableName + " ADD COLUMN " + columnName + " " + columnType;
    int32_t ret = store.ExecuteSql(alterSql);
    if (ret != OHOS::NativeRdb::E_OK) {
        NETMGR_EXT_LOG_E("add column %{public}s to %{public}s failed: %{public}d", columnName.c_str(),
            tableName.c_str(), ret);
        return ret;
    }
    NETMGR_EXT_LOG_I("add column %{public}s to %{public}s success", columnName.c_str(), tableName.c_str());
    return OHOS::NativeRdb::E_OK;
}

int32_t AddColumnsIfNotExist(OHOS::NativeRdb::RdbStore &store, const std::string &tableName,
    const std::vector<ColumnDefinition> &columns)
{
    for (const auto &column : columns) {
        int32_t ret = AddColumnIfNotExist(store, tableName, column.name, column.type);
        if (ret != OHOS::NativeRdb::E_OK) {
            return ret;
        }
    }
    return OHOS::NativeRdb::E_OK;
}
} // namespace

namespace OHOS {
namespace NetManagerStandard {
std::shared_ptr<NetFirewallDataBase> NetFirewallDataBase::instance_ = nullptr;

NetFirewallDataBase::NetFirewallDataBase()
{
    if (!std::filesystem::exists(FIREWALL_DB_PATH)) {
        std::error_code ec;
        if (std::filesystem::create_directories(FIREWALL_DB_PATH, ec)) {
            NETMGR_EXT_LOG_D("create_directories success :%{public}s", FIREWALL_DB_PATH.c_str());
        } else {
            NETMGR_EXT_LOG_E("create_directories error :%{public}s : %s", FIREWALL_DB_PATH.c_str(),
                ec.message().c_str());
        }
    }
    std::string firewallDatabaseName = FIREWALL_DB_PATH + FIREWALL_DB_NAME;
    int32_t errCode = OHOS::NativeRdb::E_OK;
    OHOS::NativeRdb::RdbStoreConfig config(firewallDatabaseName);
    config.SetSecurityLevel(NativeRdb::SecurityLevel::S1);
    NetFirewallDataBaseCallBack sqliteOpenHelperCallback;
    store_ = OHOS::NativeRdb::RdbHelper::GetRdbStore(config, DATABASE_NEW_VERSION, sqliteOpenHelperCallback, errCode);
    if (errCode == OHOS::NativeRdb::E_SQLITE_CORRUPT) {
        if (!RestoreDatabaseWhenInit()) {
            NETMGR_EXT_LOG_E("Create and restore db error");
            return;
        }
        NETMGR_EXT_LOG_I("Create db error, restore db success");
        errCode = OHOS::NativeRdb::E_OK;
    }
    if (errCode != OHOS::NativeRdb::E_OK) {
        NETMGR_EXT_LOG_E("GetRdbStore errCode :%{public}d", errCode);
    } else {
        NETMGR_EXT_LOG_D("GetRdbStore success :%{public}d", errCode);
    }
}

std::shared_ptr<NetFirewallDataBase> NetFirewallDataBase::GetInstance()
{
    if (instance_ == nullptr) {
        NETMGR_EXT_LOG_W("reset to new instance");
        instance_.reset(new NetFirewallDataBase());
        return instance_;
    }
    return instance_;
}

int32_t NetFirewallDataBase::BeginTransaction()
{
    if (store_ == nullptr) {
        NETMGR_EXT_LOG_E("BeginTransaction store_ is nullptr");
        return FIREWALL_RDB_NO_INIT;
    }
    int32_t ret = store_->BeginTransaction();
    if (ret != OHOS::NativeRdb::E_OK) {
        NETMGR_EXT_LOG_E("BeginTransaction fail :%{public}d", ret);
        return FIREWALL_RDB_EXECUTE_FAILTURE;
    }
    return FIREWALL_OK;
}

int32_t NetFirewallDataBase::Commit()
{
    if (store_ == nullptr) {
        NETMGR_EXT_LOG_E("Commit store_ is nullptr");
        return FIREWALL_RDB_NO_INIT;
    }
    bool wasInTransaction = store_->IsInTransaction();
    int32_t ret = store_->Commit();
    if (ret != OHOS::NativeRdb::E_OK) {
        NETMGR_EXT_LOG_E("Commit fail :%{public}d", ret);
        return FIREWALL_RDB_EXECUTE_FAILTURE;
    }
    if (wasInTransaction && transactionDirty_.exchange(false)) {
        BackupDatebase();
    }
    return FIREWALL_OK;
}

int32_t NetFirewallDataBase::RollBack()
{
    if (store_ == nullptr) {
        NETMGR_EXT_LOG_E("RollBack store_ is nullptr");
        return FIREWALL_RDB_NO_INIT;
    }
    int32_t ret = store_->RollBack();
    transactionDirty_.store(false);
    if (ret != OHOS::NativeRdb::E_OK) {
        NETMGR_EXT_LOG_E("RollBack fail :%{public}d", ret);
        return FIREWALL_RDB_EXECUTE_FAILTURE;
    }
    return FIREWALL_OK;
}

int64_t NetFirewallDataBase::Insert(const OHOS::NativeRdb::ValuesBucket &insertValues, const std::string tableName)
{
    if (store_ == nullptr) {
        NETMGR_EXT_LOG_E("Insert store_ is  nullptr");
        return FIREWALL_RDB_NO_INIT;
    }
    int64_t outRowId = 0;
    int32_t ret = store_->Insert(outRowId, tableName, insertValues);
    NETMGR_EXT_LOG_D("Insert id=%{public}" PRIu64 "", outRowId);
    if (ret == OHOS::NativeRdb::E_SQLITE_CORRUPT) {
        NETMGR_EXT_LOG_E("Insert error, restore db");
        if (RestoreDatabase() && store_ != nullptr) {
            ret = store_->Insert(outRowId, tableName, insertValues);
        }
    }
    if (ret != OHOS::NativeRdb::E_OK) {
        NETMGR_EXT_LOG_E("Insert ret :%{public}d", ret);
        return FIREWALL_RDB_EXECUTE_FAILTURE;
    }
    if (tableName == FIREWALL_TABLE_NAME || tableName == FIREWALL_CHAIN_TABLE) {
        if (store_->IsInTransaction()) {
            transactionDirty_.store(true);
        } else {
            BackupDatebase();
        }
    }
    return outRowId;
}


int32_t NetFirewallDataBase::Update(const std::string &tableName, int32_t &changedRows,
    const OHOS::NativeRdb::ValuesBucket &values, const std::string &whereClause,
    const std::vector<std::string> &whereArgs)
{
    if (store_ == nullptr) {
        NETMGR_EXT_LOG_E("Update(whereClause) store_ is nullptr");
        return FIREWALL_RDB_NO_INIT;
    }
    int32_t ret = store_->Update(changedRows, tableName, values, whereClause, whereArgs);
    if (ret == OHOS::NativeRdb::E_SQLITE_CORRUPT) {
        NETMGR_EXT_LOG_E("Update error, restore db");
        if (RestoreDatabase() && store_ != nullptr) {
            ret = store_->Update(changedRows, tableName, values, whereClause, whereArgs);
        }
    }
    if (ret != OHOS::NativeRdb::E_OK) {
        NETMGR_EXT_LOG_E("Update(whereClause) ret :%{public}d", ret);
        return FIREWALL_RDB_EXECUTE_FAILTURE;
    }
    if (tableName == FIREWALL_TABLE_NAME || tableName == FIREWALL_CHAIN_TABLE) {
        if (store_->IsInTransaction()) {
            transactionDirty_.store(true);
        } else {
            BackupDatebase();
        }
    }
    return FIREWALL_OK;
}


int32_t NetFirewallDataBase::Delete(const std::string &tableName, int32_t &changedRows, const std::string &whereClause,
    const std::vector<std::string> &whereArgs)
{
    if (store_ == nullptr) {
        NETMGR_EXT_LOG_E("Delete store_ is nullptr");
        return FIREWALL_RDB_NO_INIT;
    }
    int32_t ret = store_->Delete(changedRows, tableName, whereClause, whereArgs);
    if (ret == OHOS::NativeRdb::E_SQLITE_CORRUPT) {
        NETMGR_EXT_LOG_E("Delete error, restore db");
        if (RestoreDatabase() && store_ != nullptr) {
            ret = store_->Delete(changedRows, tableName, whereClause, whereArgs);
        }
    }
    if (ret != OHOS::NativeRdb::E_OK) {
        NETMGR_EXT_LOG_E("Delete(whereClause) ret :%{public}d", ret);
        return FIREWALL_RDB_EXECUTE_FAILTURE;
    }
    if (tableName == FIREWALL_TABLE_NAME || tableName == FIREWALL_CHAIN_TABLE) {
        if (store_->IsInTransaction()) {
            transactionDirty_.store(true);
        } else {
            BackupDatebase();
        }
    }
    return FIREWALL_OK;
}


std::shared_ptr<OHOS::NativeRdb::ResultSet> NetFirewallDataBase::Query(
    const OHOS::NativeRdb::AbsRdbPredicates &predicates, const std::vector<std::string> &columns)
{
    if (store_ == nullptr) {
        NETMGR_EXT_LOG_E("Query(AbsRdbPredicates) store_ is nullptr");
        return nullptr;
    }
    return store_->Query(predicates, columns);
}

int32_t NetFirewallDataBase::Count(int64_t &outValue, const OHOS::NativeRdb::AbsRdbPredicates &predicates)
{
    if (store_ == nullptr) {
        NETMGR_EXT_LOG_E("Count(AbsRdbPredicates) store_ is nullptr");
        return FIREWALL_RDB_NO_INIT;
    }
    return store_->Count(outValue, predicates);
}

std::shared_ptr<OHOS::NativeRdb::ResultSet> NetFirewallDataBase::QuerySql(const std::string &sql,
    const std::vector<std::string> &selectionArgs)
{
    if (store_ == nullptr) {
        NETMGR_EXT_LOG_E("QuerySql(AbsRdbPredicates) store_ is nullptr");
        return nullptr;
    }
    return store_->QuerySql(sql, selectionArgs);
}

void NetFirewallDataBase::BackupDatebase()
{
    if (store_ == nullptr) {
        NETMGR_EXT_LOG_E("store_ is null");
        return;
    }

    if (backing_.exchange(true)) {
        NETMGR_EXT_LOG_I("Backup is processing");
        return;
    }
    std::string fileName = FIREWALL_DB_PATH + FIREWALL_BACKUP_DB_NAME;
    std::thread thread([fileName, rdbStore = store_] {
        auto errCode = rdbStore->Backup(fileName);
        NetFirewallDataBase::GetInstance()->backing_ = false;
        if (errCode != E_OK) {
            NETMGR_EXT_LOG_E("Backup Datebase error");
            return;
        }
        NETMGR_EXT_LOG_D("Backup Datebase success");
    });
    thread.detach();
}

bool NetFirewallDataBase::RestoreDatabaseWhenInit()
{
    std::string backupFile = FIREWALL_DB_PATH + FIREWALL_BACKUP_DB_NAME;
    if (access(backupFile.c_str(), F_OK) != 0) {
        NETMGR_EXT_LOG_I("Backup db is not exist");
        return false;
    }
    std::string firewallFile = FIREWALL_DB_PATH + FIREWALL_DB_NAME;
    if (rename(backupFile.c_str(), firewallFile.c_str()) != 0) {
        return false;
    }
    int32_t errCode = OHOS::NativeRdb::E_OK;
    OHOS::NativeRdb::RdbStoreConfig config(firewallFile);
    config.SetSecurityLevel(NativeRdb::SecurityLevel::S1);
    NetFirewallDataBaseCallBack sqliteOpenHelperCallback;
    store_ = OHOS::NativeRdb::RdbHelper::GetRdbStore(config, DATABASE_NEW_VERSION, sqliteOpenHelperCallback, errCode);
    if (errCode != OHOS::NativeRdb::E_OK) {
        NETMGR_EXT_LOG_E("Restore GetRdbStore errCode :%{public}d", errCode);
        return false;
    } else {
        NETMGR_EXT_LOG_D("Restore GetRdbStore success");
    }
    return true;
}

bool NetFirewallDataBase::RestoreDatabase()
{
    if (store_ == nullptr) {
        NETMGR_EXT_LOG_E("store_ is null");
        return false;
    }
    auto fileName = FIREWALL_DB_PATH + FIREWALL_BACKUP_DB_NAME;
    if (access(fileName.c_str(), F_OK) != 0) {
        NETMGR_EXT_LOG_I("Backup db is not exist");
        return false;
    }
    int32_t errCode = store_->Restore(fileName);
    if (errCode == E_OK) {
        NETMGR_EXT_LOG_I("Restore db success");
        return true;
    }

    // Failed to restore the db. Try to rebuild the db from the backup db.
    store_ = nullptr;
    return RestoreDatabaseWhenInit();
}

int32_t NetFirewallDataBaseCallBack::OnCreate(OHOS::NativeRdb::RdbStore &store)
{
    std::map<std::string, std::string> netfirewallTableMap;
    netfirewallTableMap.insert(std::pair<std::string, std::string>(FIREWALL_TABLE_NAME, CREATE_FIREWALL_TABLE));
    netfirewallTableMap.insert(std::pair<std::string, std::string>(INTERCEPT_RECORD_TABLE, CREATE_RECORD_TABLE));
    netfirewallTableMap.insert(std::pair<std::string, std::string>(FIREWALL_CHAIN_TABLE, CREATE_CHAIN_TABLE));
    netfirewallTableMap.insert(std::pair<std::string, std::string>(FIREWALL_META_TABLE, CREATE_FIREWALL_META_TABLE));
    for (const auto &pair : netfirewallTableMap) {
        std::string sql = pair.second;
        int32_t ret = store.ExecuteSql(sql);
        if (ret != OHOS::NativeRdb::E_OK) {
            NETMGR_EXT_LOG_E("OnCreate %{public}s, failed: %{public}d", pair.first.c_str(), ret);
            return FIREWALL_RDB_EXECUTE_FAILTURE;
        }
        NETMGR_EXT_LOG_D("DB OnCreate Done %{public}s ", pair.first.c_str());
    }
    int32_t idxRet = store.ExecuteSql(CREATE_INTERCEPT_RULEID_INDEX);
    if (idxRet != OHOS::NativeRdb::E_OK) {
        NETMGR_EXT_LOG_E("OnCreate idx_intercept_ruleId failed: %{public}d", idxRet);
        return FIREWALL_RDB_EXECUTE_FAILTURE;
    }
    return FIREWALL_OK;
}

int32_t NetFirewallDataBaseCallBack::OnUpgrade(OHOS::NativeRdb::RdbStore &store, int32_t oldVersion, int32_t newVersion)
{
    NETMGR_EXT_LOG_D("DB OnUpgrade Enter: %{public}d -> %{public}d", oldVersion, newVersion);
    if (newVersion != DATABASE_NEW_VERSION || oldVersion >= newVersion) {
        return FIREWALL_OK;
    }

    // v1 -> v2: interface column of firewallRule
    int32_t ret = AddColumnIfNotExist(store, FIREWALL_TABLE_NAME, "interface", "TEXT");
    if (ret != OHOS::NativeRdb::E_OK) {
        return ret;
    }

    const std::vector<ColumnDefinition> ruleColumns = {
        { "chainId", "INTEGER NOT NULL DEFAULT 0" },
        { "priority", "INTEGER NOT NULL DEFAULT 0" },
        { "isLogEnabled", "INTEGER NOT NULL DEFAULT 0" },
        { "ownerAppId", "INTEGER NOT NULL DEFAULT -1" },
    };
    ret = AddColumnsIfNotExist(store, FIREWALL_TABLE_NAME, ruleColumns);
    if (ret != OHOS::NativeRdb::E_OK) {
        return ret;
    }

    // v2 -> v3: hit information columns of interceptRecord
    const std::vector<ColumnDefinition> recordColumns = {
        { "ruleId", "INTEGER NOT NULL DEFAULT 0" },
        { "chainId", "INTEGER NOT NULL DEFAULT 0" },
        { "action", "INTEGER NOT NULL DEFAULT -1" },
        { "ownerAppId", "INTEGER NOT NULL DEFAULT -1" },
    };
    ret = AddColumnsIfNotExist(store, INTERCEPT_RECORD_TABLE, recordColumns);
    if (ret != OHOS::NativeRdb::E_OK) {
        return ret;
    }

    // v2 -> v3: firewallChain table
    ret = store.ExecuteSql(CREATE_CHAIN_TABLE);
    if (ret != OHOS::NativeRdb::E_OK) {
        NETMGR_EXT_LOG_E("OnUpgrade create firewallChain table failed: %{public}d", ret);
        return ret;
    }
    // v2 -> v3: firewallMeta table and interceptRecord.ruleId index (ruleId allocator
    // watermark); introduced together with version 3, so no per-open supplement is needed.
    ret = store.ExecuteSql(CREATE_FIREWALL_META_TABLE);
    if (ret != OHOS::NativeRdb::E_OK) {
        NETMGR_EXT_LOG_E("OnUpgrade create firewallMeta table failed: %{public}d", ret);
        return ret;
    }
    ret = store.ExecuteSql(CREATE_INTERCEPT_RULEID_INDEX);
    if (ret != OHOS::NativeRdb::E_OK) {
        NETMGR_EXT_LOG_E("OnUpgrade create idx_intercept_ruleId failed: %{public}d", ret);
        return ret;
    }
    return FIREWALL_OK;
}

int32_t NetFirewallDataBaseCallBack::OnDowngrade(OHOS::NativeRdb::RdbStore &store, int32_t oldVersion,
    int32_t newVersion)
{
    NETMGR_EXT_LOG_D("DB OnDowngrade Enter");
    (void)store;
    (void)oldVersion;
    (void)newVersion;
    return FIREWALL_OK;
}
} // namespace NetManagerStandard
} // namespace OHOS