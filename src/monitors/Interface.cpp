#include "calf/StlLogger.h"
#include "capiocl.hpp"
#include "capiocl/monitor.h"

bool capiocl::monitor::MonitorInterface::isCommitted(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    std::string msg = "Attempted to use MonitorInterface as Monitor backend to check commit for: ";
    msg += path.string();
    throw MonitorException(msg);
}

void capiocl::monitor::MonitorInterface::setCommitted(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    std::string msg = "Attempted to use MonitorInterface as Monitor backend to set commit for: ";
    msg += path.string();
    throw MonitorException(msg);
}

std::optional<bool>
capiocl::monitor::MonitorInterface::increaseCloseCount(const std::filesystem::path &,
                                                       const long threshold) const {
    if (threshold <= 1) {
        throw std::invalid_argument("Persistent ON_CLOSE threshold must be greater than one");
    }
    return std::nullopt;
}

void capiocl::monitor::MonitorInterface::setHomeNode(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    std::string msg = "Attempted to use MonitorInterface as Monitor backend to set commit for: ";
    msg += path.string();
    throw MonitorException(msg);
}

std::string
capiocl::monitor::MonitorInterface::getHomeNode(const std::filesystem::path &path) const {
    START_LOG(calf_current_tid(), "call()");
    std::string msg = "Attempted to use MonitorInterface as Monitor backend to set commit for: ";
    msg += path.string();
    throw MonitorException(msg);
}

void capiocl::monitor::MonitorInterface::setWorkflowName(
    [[maybe_unused]] const std::string &name) const {
    START_LOG(calf_current_tid(), "call(name=%s)", name.c_str());
}
