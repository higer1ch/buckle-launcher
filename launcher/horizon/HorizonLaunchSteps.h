// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <memory>

#include "LoggedProcess.h"
#include "launch/LaunchStep.h"
#include "minecraft/auth/AuthSession.h"
#include "minecraft/launch/MinecraftTarget.h"

class HorizonInstance;

namespace Horizon {

/// What the steps of one launch share: the build they settled on.
struct LaunchState {
    QString tag;
};
using LaunchStatePtr = std::shared_ptr<LaunchState>;

/// Refuses to go on unless the session is a Microsoft account that owns Minecraft: Java Edition.
class CheckOwnerStep : public LaunchStep {
    Q_OBJECT
   public:
    CheckOwnerStep(LaunchTask* parent, AuthSessionPtr session) : LaunchStep(parent), m_session(std::move(session)) {}
    bool canAbort() const override { return false; }

   protected:
    void executeTask() override;

   private:
    AuthSessionPtr m_session;
};

/// Settles on a build and makes it playable: the signed lists, the build, the owner's Minecraft files,
/// Java and horizon-prepare, each skipped when already done. Online it updates; offline it uses what is there.
class PrepareStep : public LaunchStep {
    Q_OBJECT
   public:
    PrepareStep(LaunchTask* parent, HorizonInstance* instance, LaunchStatePtr state, bool online);
    bool canAbort() const override { return true; }
    bool abort() override;
    void proceed() override;

   protected:
    void executeTask() override;

   private:
    void runNext();
    void chooseBuild();
    HorizonInstance* m_instance;
    LaunchStatePtr m_state;
    bool m_online;
    int m_stage = 0;
    Task::Ptr m_current;
};

/// Starts horizon-client and hands it the session on standard input.
class GameStep : public LaunchStep {
    Q_OBJECT
   public:
    GameStep(LaunchTask* parent, HorizonInstance* instance, LaunchStatePtr state, AuthSessionPtr session, MinecraftTarget::Ptr target);
    bool canAbort() const override { return true; }
    bool abort() override;

    /// The session JSON Horizon reads (docs/api/launch.md, "The session JSON").
    static QByteArray sessionJson(const AuthSession& session);

   protected:
    void executeTask() override;

   public slots:
    void proceed() override;

   private:
    void onState(LoggedProcess::State state);
    void onLog(QStringList lines, MessageLevel level);
    HorizonInstance* m_instance;
    LaunchStatePtr m_state;
    AuthSessionPtr m_session;
    MinecraftTarget::Ptr m_target;
    LoggedProcess m_process;
    QString m_crashReport;
    bool m_singlePlayerOnly = false;
};

}  // namespace Horizon
