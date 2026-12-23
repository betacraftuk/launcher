#include "AccountList.hpp"

#include <fstream>

#include <nlohmann/json.hpp>

#include "../util/JsonUtils.hpp"
#include "AuthResult.hpp"
#include "Logger.hpp"
#include "MicrosoftAuth.hpp"

namespace core {
std::string AccountList::selected;
std::vector<Account> AccountList::accounts;

std::vector<std::string> AccountList::forbidden_access_tokens;
std::vector<std::string> AccountList::forbidden_profile_ids;

void readAccounts(const nlohmann::json &accounts, std::vector<Account> &list) {
    for (auto &account : accounts) {
        list.emplace_back(account);
    }
}

void AccountList::init(const std::string &pathToList) {
    nlohmann::json _accounts;
    jsonutils::readFile(pathToList, _accounts);

    selected = _accounts.value("selected", "");

    readAccounts(_accounts["accounts"], accounts);
    registerSensitiveData();
    Logger::log("init", "Accounts: % entries", {std::to_string(accounts.size())});
}

void AccountList::update() {
    nlohmann::json _accounts;
    _accounts["selected"] = selected;
    _accounts["accounts"] = nlohmann::json::array();

    for (auto &account : accounts) {
        _accounts["accounts"].push_back(account.toJson());
    }

    jsonutils::writeFile("accounts.json", _accounts);
}

void AccountList::add(const Account &account) {
    accounts.push_back(account);
    registerSensitiveData(account, true);
}

void AccountList::remove(const std::string &uuid) {
    if (!selected.empty() && selected == uuid) {
        selected = "";
    }

    const auto it = std::find_if(accounts.begin(), accounts.end(), [&uuid](const Account &account) { return account.getUuid() == uuid; });

    if (it != accounts.end()) {
        accounts.erase(it);
    }
}

void AccountList::update(const Account &account) {
    const auto it =
        std::find_if(accounts.begin(), accounts.end(), [&account](const Account &acc) { return acc.getUuid() == account.getUuid(); });

    if (it != accounts.end()) {
        it->updateFrom(account, FileSystem::now());
        registerSensitiveData(account, false);
    } else {
        add(account);
    }
}

std::shared_ptr<AuthResult> AccountList::refresh(const std::string &uuid) {
    const auto account = get(uuid);
    if (account == nullptr) {
        return std::make_shared<AuthResult>(nullptr, "missing_account");
    }

    std::shared_ptr<AuthResult> result = nullptr;
    if (account->getType() == Account::Type::MICROSOFT) {
        const auto msAuth = MicrosoftAuth(account->getRefreshToken());
        result = msAuth.authenticate();
    }

    if (result == nullptr) {
        return std::make_shared<AuthResult>(nullptr, "unsupported_account");
    }

    if (result->hasFailed()) {
        if (!result->hasFailedOffline() && !result->hasFailedTempUnavailability()) {
            remove(uuid);
        }
    } else {
        update(*result->getAccount());
    }

    update();

    return result;
}

void AccountList::select(const std::string &uuid) {
    selected = uuid;
}

std::shared_ptr<Account> AccountList::get(const std::string &uuid) {
    if (accounts.empty()) {
        return {nullptr};
    }

    const auto it = std::find_if(accounts.begin(), accounts.end(), [&uuid](const Account &acc) { return acc.getUuid() == uuid; });

    if (it == accounts.end()) {
        return {nullptr};
    }

    return std::make_shared<Account>(it->getUuid(),
        it->getGamerTag(),
        it->getUsername(),
        it->getAccessToken(),
        it->getRefreshToken(),
        it->getMinecraftAccessToken(),
        it->getType(),
        it->getLastRefreshed());
}

std::shared_ptr<Account> AccountList::getSelected() {
    return get(selected);
}

std::shared_ptr<Account> AccountList::getOrSelected(const std::string &uuid) {
    if (!uuid.empty()) {
        const auto account = get(uuid);
        if (account != nullptr) {
            return account;
        }
    }

    return getSelected();
}

std::vector<Account> AccountList::list() {
    return accounts;
}

void AccountList::registerSensitiveData() {
    for (auto &acc : list()) {
        if (acc.getType() != Account::Type::MICROSOFT) {
            continue;
        }
        registerSensitiveData(acc, true);
    }
}

void AccountList::registerSensitiveData(const Account &account, const bool uuid) {
    forbidden_access_tokens.push_back(account.getMinecraftAccessToken());

    if (uuid) {
        forbidden_profile_ids.push_back(account.getUuid());
    }
}
} // namespace core
