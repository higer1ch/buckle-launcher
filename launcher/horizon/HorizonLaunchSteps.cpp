// SPDX-License-Identifier: GPL-3.0-only
#include "HorizonLaunchSteps.h"

#include <QJsonDocument>
#include <QJsonObject>

#include "FileSystem.h"
#include "HorizonDistUpdateTask.h"
#include "HorizonInstallTasks.h"
#include "HorizonInstance.h"
#include "HorizonStore.h"
#include "launch/LaunchTask.h"

namespace Horizon {

// ---------------------------------------------------------------- owner

void CheckOwnerStep::executeTask()
{
    QString why;
    if (!HorizonInstance::sessionMayPlay(m_session, &why)) {
        emit logLine(why, MessageLevel::Fatal);
        emitFailed(why);
        return;
    }
    emitSucceeded();
}

// ---------------------------------------------------------------- prepare

PrepareStep::PrepareStep(LaunchTask* parent, HorizonInstance* instance, LaunchStatePtr state, bool online)
    : LaunchStep(parent), m_instance(instance), m_state(std::move(state)), m_online(online)
{}

bool PrepareStep::abort()
{
    if (m_current)
        m_current->abort();
    emitAborted();
    return true;
}

void PrepareStep::executeTask()
{
    m_stage = 0;
    // the launch controller opens a modal progress dialog here and calls proceed() from it
    emit progressReportingRequest();
}

void PrepareStep::proceed()
{
    if (m_stage == 0)
        runNext();
}

void PrepareStep::chooseBuild()
{
    const QString wanted = m_instance->wantedBuild();
    QString tag = wanted;
    if (tag.isEmpty()) {
        QString error;
        if (auto newest = Store::newestBuild(&error)) {
            tag = newest->tag;
        } else {
            const auto installed = Store::installedBuilds();
            if (!installed.isEmpty())
                tag = installed.first();
        }
    }
    // offline, an installed build beats one that can't be downloaded
    if (!m_online && !Store::isBuildInstalled(tag)) {
        const auto installed = Store::installedBuilds();
        if (!installed.isEmpty() && wanted.isEmpty())
            tag = installed.first();
    }
    m_state->tag = tag;
}

void PrepareStep::runNext()
{
    if (!isRunning())
        return;
    // 0 lists, 1 choose, 2 build, 3 minecraft files, 4 java, 5 prepare
    Task::Ptr next;
    switch (m_stage++) {
        case 0:
            if (m_online) {
                emit logLine(tr("Checking Horizon's signed lists..."), MessageLevel::Launcher);
                next = makeShared<DistUpdateTask>(false);
            }
            break;
        case 1:
            chooseBuild();
            if (m_state->tag.isEmpty()) {
                const auto why = tr("No Horizon build is available: connect to the Internet once to download one.");
                emit logLine(why, MessageLevel::Fatal);
                emitFailed(why);
                return;
            }
            emit logLine(tr("Horizon build: %1").arg(m_state->tag), MessageLevel::Launcher);
            break;
        case 2:
            next = makeShared<BuildInstallTask>(m_state->tag);
            break;
        case 3:
            next = makeShared<MinecraftFilesTask>(m_state->tag);
            break;
        case 4:
            next = makeShared<JavaRuntimeTask>(m_state->tag);
            break;
        case 5:
            next = makeShared<PrepareTask>(m_state->tag);
            break;
        default:
            m_instance->setLastBuild(m_state->tag);
            emitSucceeded();
            return;
    }
    if (!next) {
        runNext();
        return;
    }
    m_current = next;
    connect(next.get(), &Task::status, this, [this](const QString& s) {
        setStatus(s);
        emit logLine(s, MessageLevel::Launcher);
    });
    connect(next.get(), &Task::details, this, &PrepareStep::setDetails);
    connect(next.get(), &Task::progress, this, &PrepareStep::setProgress);
    connect(next.get(), &Task::failed, this, [this](const QString& reason) {
        emit logLine(reason, MessageLevel::Fatal);
        emitFailed(reason);
    });
    connect(next.get(), &Task::aborted, this, [this] { emitAborted(); });
    connect(next.get(), &Task::succeeded, this, &PrepareStep::runNext);
    next->start();
}

// ---------------------------------------------------------------- game

GameStep::GameStep(LaunchTask* parent, HorizonInstance* instance, LaunchStatePtr state, AuthSessionPtr session, MinecraftTarget::Ptr target)
    : LaunchStep(parent)
    , m_instance(instance)
    , m_state(std::move(state))
    , m_session(std::move(session))
    , m_target(std::move(target))
    , m_process(QStringConverter::Utf8)
{
    connect(&m_process, &LoggedProcess::log, this, &GameStep::onLog);
    connect(&m_process, &LoggedProcess::stateChanged, this, &GameStep::onState);
}

QByteArray GameStep::sessionJson(const AuthSession& session)
{
    QJsonObject obj;
    obj["name"] = session.player_name;
    obj["uuid"] = session.uuid;
    obj["access_token"] = session.access_token;
    obj["user_type"] = "msa";
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

void GameStep::executeTask()
{
    const QString exe = Store::clientExecutable(m_state->tag);
    if (exe.isEmpty()) {
        emitFailed(tr("The Horizon build %1 is not installed.").arg(m_state->tag));
        return;
    }
    const QString gameDir = m_instance->gameRoot();
    QStringList args{ "--resources", Store::preparedDir(m_state->tag), "--game-dir", gameDir, "--home", gameDir };

    auto settings = m_instance->settings();
    if (settings->get("LaunchMaximized").toBool()) {
        args << "--fullscreen";
    } else {
        args << "--width" << QString::number(settings->get("MinecraftWinWidth").toInt()) << "--height"
             << QString::number(settings->get("MinecraftWinHeight").toInt());
    }

    // An owner playing offline (servers down, or "Launch offline"): single-player only, no session
    m_singlePlayerOnly = m_session->launchMode != LaunchMode::Normal;
    if (m_singlePlayerOnly) {
        args << "--developer-single-player";
        emit logLine(tr("Offline: Horizon starts in single-player only, without your session."), MessageLevel::Launcher);
    } else {
        args << "--session-stdin";
    }

    if (m_target) {
        if (!m_target->world.isEmpty()) {
            args << "--quickPlaySingleplayer" << m_target->world;
        } else if (!m_singlePlayerOnly && !m_target->address.isEmpty()) {
            args << "--quickPlayMultiplayer" << QString("%1:%2").arg(m_target->address).arg(m_target->port);
        }
    }

    emit logLine(tr("Horizon command line:\n  %1 %2\n").arg(exe, args.join(' ')), MessageLevel::Launcher);
    m_process.setWorkingDirectory(Store::buildBinDir(m_state->tag));
    m_process.setProcessEnvironment(m_instance->createLaunchEnvironment());
    m_process.setDetachable(true);
    m_process.start(exe, args);
}

void GameStep::onLog(QStringList lines, MessageLevel level)
{
    static const QString crashLine = "Horizon: crash report saved to ";
    for (const auto& line : lines) {
        const auto at = line.indexOf(crashLine);
        if (at >= 0)
            m_crashReport = line.mid(at + crashLine.size()).trimmed();
    }
    emit logLines(lines, level);
}

void GameStep::onState(LoggedProcess::State state)
{
    switch (state) {
        case LoggedProcess::FailedToStart: {
            const auto why = tr("Could not start Horizon: %1").arg(m_process.errorString());
            emit logLine(why, MessageLevel::Fatal);
            emitFailed(why);
            return;
        }
        case LoggedProcess::Running:
            emit logLine(tr("Horizon process ID: %1\n").arg(m_process.processId()), MessageLevel::Launcher);
            m_parent->setPid(m_process.processId());
            if (!m_singlePlayerOnly) {
                // the token goes only through the pipe, never the command line or a file
                m_process.write(sessionJson(*m_session));
            }
            m_process.closeWriteChannel();
            emit readyForLaunch();
            break;
        case LoggedProcess::Aborted:
        case LoggedProcess::Crashed:
        case LoggedProcess::Finished: {
            m_parent->setPid(-1);
            m_instance->setMinecraftRunning(false);
            const int code = m_process.exitCode();
            if (state == LoggedProcess::Finished && code == 0) {
                emitSucceeded();
                return;
            }
            QString why;
            switch (code) {
                case 2:
                    why = tr("Horizon refused Buckle's command line (exit code 2): this Horizon build may be too new for this Buckle.");
                    break;
                default:
                    why = tr("Horizon stopped with an error (exit code %1).").arg(code);
            }
            if (!m_crashReport.isEmpty())
                why += "\n" + tr("Crash report: %1").arg(m_crashReport);
            emit logLine(why, MessageLevel::Fatal);
            emitFailed(why);
            return;
        }
        default:
            break;
    }
}

void GameStep::proceed()
{
    m_instance->setMinecraftRunning(true);
}

bool GameStep::abort()
{
    auto state = m_process.state();
    if (state == LoggedProcess::Running || state == LoggedProcess::Starting)
        m_process.kill();
    return true;
}

}  // namespace Horizon
