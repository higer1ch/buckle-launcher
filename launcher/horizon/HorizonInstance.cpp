// SPDX-License-Identifier: GPL-3.0-only
#include "HorizonInstance.h"

#include <QAction>
#include <QDir>
#include <QMenu>

#include "Application.h"
#include "FileSystem.h"
#include "MMCTime.h"
#include "HorizonLaunchSteps.h"
#include "launch/LaunchTask.h"
#include "launch/steps/TextPrint.h"
#include "minecraft/launch/CreateGameFolders.h"

HorizonInstance::HorizonInstance(SettingsObject* globalSettings, std::unique_ptr<SettingsObject> settings, const QString& rootDir)
    : MinecraftInstance(globalSettings, std::move(settings), rootDir)
{}

void HorizonInstance::loadSpecificSettings()
{
    if (isSpecificSettingsLoaded())
        return;
    MinecraftInstance::loadSpecificSettings();
    // MinecraftInstance marks every instance it loads as OneSix
    m_settings->set("InstanceType", TypeName);
    m_settings->registerSetting("HorizonBuild", "");
    m_settings->registerSetting("HorizonLastBuild", "");
}

QString HorizonInstance::typeName() const
{
    return TypeName;
}

QString HorizonInstance::wantedBuild()
{
    return settings()->get("HorizonBuild").toString();
}

QString HorizonInstance::lastBuild()
{
    return settings()->get("HorizonLastBuild").toString();
}

void HorizonInstance::setLastBuild(const QString& tag)
{
    settings()->set("HorizonLastBuild", tag);
}

void HorizonInstance::populateLaunchMenu(QMenu* menu)
{
    QAction* normal = menu->addAction(tr("&Launch"));
    normal->setShortcut(QKeySequence::Open);
    QAction* offline = menu->addAction(tr("Launch &Offline (single-player)"));
    offline->setShortcut(QKeySequence(tr("Ctrl+Shift+O")));
    connect(normal, &QAction::triggered, [this] { APPLICATION->launch(this); });
    connect(offline, &QAction::triggered, [this] { APPLICATION->launch(this, LaunchMode::Offline); });
}

QString HorizonInstance::modsRoot() const
{
    return FS::PathCombine(gameRoot(), "horizon-mods");
}

QStringList HorizonInstance::getLogFileSearchPaths()
{
    return { FS::PathCombine(gameRoot(), "crash-reports"), FS::PathCombine(gameRoot(), "logs"), gameRoot() };
}

QString HorizonInstance::getStatusbarDescription()
{
    QString build = lastBuild();
    if (build.isEmpty())
        build = wantedBuild();
    QString out = build.isEmpty() ? tr("Horizon (Minecraft rewritten in Rust)") : tr("Horizon %1").arg(build);
    if (totalTimePlayed() > 0) {
        out += ", " + tr("played for %1").arg(Time::prettifyDuration(totalTimePlayed(), false));
    }
    return out;
}

QMap<QString, QString> HorizonInstance::getVariables()
{
    QMap<QString, QString> out;
    out.insert("INST_NAME", name());
    out.insert("INST_ID", id());
    out.insert("INST_DIR", QDir::toNativeSeparators(QDir(instanceRoot()).absolutePath()));
    out.insert("INST_MC_DIR", QDir::toNativeSeparators(QDir(gameRoot()).absolutePath()));
    out.insert("NO_COLOR", "1");
    return out;
}

QStringList HorizonInstance::verboseDescription(AuthSessionPtr session, MinecraftTarget::Ptr)
{
    QStringList out;
    out << "Horizon instance: " + name();
    out << "Game folder: " + gameRoot();
    if (session)
        out << "Player: " + session->player_name;
    return out;
}

bool HorizonInstance::sessionMayPlay(const AuthSessionPtr& session, QString* why)
{
    auto refuse = [why](const QString& text) {
        if (why)
            *why = text;
        return false;
    };
    if (!session || session->launchMode == LaunchMode::Demo)
        return refuse(tr("Horizon is only for players who own Minecraft: Java Edition. Add your Microsoft account in Accounts, "
                         "then start the instance again."));
    if (session->accountKind != "msa")
        return refuse(tr("Horizon starts only with a Microsoft account that owns Minecraft: Java Edition, not with an %1 account. "
                         "Choose your Microsoft account for this instance.")
                          .arg(session->accountKind == "ely" ? "Ely.by" : tr("offline")));
    if (!session->ownsMinecraft)
        return refuse(tr("Microsoft says this account does not own Minecraft: Java Edition, which Horizon needs: it is made from "
                         "your own copy of the game."));
    return true;
}

LaunchTask* HorizonInstance::createLaunchTask(AuthSessionPtr session, MinecraftTarget::Ptr targetToJoin)
{
    updateRuntimeContext();
    auto process = LaunchTask::create(this);
    auto pptr = process.get();
    auto state = std::make_shared<Horizon::LaunchState>();

    process->appendStep(makeShared<TextPrint>(pptr, "Horizon instance folder is:\n  " + gameRoot() + "\n", MessageLevel::Launcher));
    process->appendStep(makeShared<Horizon::CheckOwnerStep>(pptr, session));
    process->appendStep(makeShared<CreateGameFolders>(pptr));

    if (!targetToJoin && settings()->get("JoinServerOnLaunch").toBool()) {
        QString address = settings()->get("JoinServerOnLaunchAddress").toString();
        if (!address.isEmpty()) {
            targetToJoin.reset(new MinecraftTarget(MinecraftTarget::parse(address, false)));
        } else {
            QString world = settings()->get("JoinWorldOnLaunch").toString();
            if (!world.isEmpty())
                targetToJoin.reset(new MinecraftTarget(MinecraftTarget::parse(world, true)));
        }
    }

    const bool online = session && session->launchMode == LaunchMode::Normal;
    process->appendStep(makeShared<Horizon::PrepareStep>(pptr, this, state, online));
    process->appendStep(makeShared<Horizon::GameStep>(pptr, this, state, session, targetToJoin));

    // the token never shows in the log
    if (session)
        process->setCensorFilter(createCensorFilterFromSession(session));

    m_launchProcess = std::move(process);
    emit launchTaskChanged(m_launchProcess.get());
    return m_launchProcess.get();
}
