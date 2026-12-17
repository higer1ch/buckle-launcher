// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QJsonObject>
#include <QProcess>

#include "net/NetJob.h"
#include "tasks/Task.h"

namespace Horizon {

/// What a game build pins (its research-lock.json): the Minecraft version and files it is prepared from, and its Java.
struct BuildPins {
    QString minecraft;
    QString manifestSha1;
    QString clientSha1;
    QString serverSha1;
    int javaMajor = 0;

    QString manifestUrl() const;
    bool isValid() const { return !minecraft.isEmpty() && manifestSha1.size() == 40 && javaMajor > 0; }
};
BuildPins readPins(const QString& tag, QString* error = nullptr);

/// Downloads a game build listed in the verified releases list, checks its size and SHA-256 against
/// the list and unpacks it into <data>/horizon/builds/<tag>. Does nothing if it is already there.
class BuildInstallTask : public Task {
    Q_OBJECT
   public:
    explicit BuildInstallTask(QString tag);
    bool canAbort() const override { return true; }
    bool abort() override;

   protected:
    void executeTask() override;

   private:
    void unpack(const QString& archive);
    QString m_tag;
    NetJob::Ptr m_job;
};

/// Downloads the owner's Minecraft files the build pins: the version file Horizon knows (not the newest one Mojang
/// serves), client and server jars, libraries and assets, in the official launcher's layout, each checked by SHA-1.
class MinecraftFilesTask : public Task {
    Q_OBJECT
   public:
    explicit MinecraftFilesTask(QString tag);
    bool canAbort() const override { return true; }
    bool abort() override;

   protected:
    void executeTask() override;

   private:
    void downloadAll(const QByteArray& versionJson);
    void downloadAssets(const QJsonObject& assetIndex);
    void markComplete();
    QString m_tag;
    BuildPins m_pins;
    NetJob::Ptr m_job;
};

/// Makes sure a Mojang Java runtime of the build's major version is in Buckle's Java folder.
class JavaRuntimeTask : public Task {
    Q_OBJECT
   public:
    explicit JavaRuntimeTask(QString tag);
    bool canAbort() const override { return true; }
    bool abort() override;

    /// the java home a finished task found or installed
    QString javaHome() const { return m_javaHome; }
    /// a runtime of `major` already in Buckle's Java folder, empty if none
    static QString findInstalled(int major);

   protected:
    void executeTask() override;

   private:
    QString m_tag;
    QString m_javaHome;
    Task::Ptr m_task;
    NetJob::Ptr m_job;
};

/// Runs horizon-prepare: `--check` first, and `--prepare --complete` when the check asks for it.
class PrepareTask : public Task {
    Q_OBJECT
   public:
    explicit PrepareTask(QString tag);
    bool canAbort() const override { return true; }
    bool abort() override;

   protected:
    void executeTask() override;

   private:
    void prepare();
    void readProgress();
    QString m_tag;
    QProcess* m_process = nullptr;
    QString m_lastError;
    QStringList m_lastMessages;
};

}  // namespace Horizon
