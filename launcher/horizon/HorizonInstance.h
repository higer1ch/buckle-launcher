// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "minecraft/MinecraftInstance.h"

/// An instance that plays Horizon (Minecraft rewritten in Rust, github.com/horizon-rust/horizon) instead of Java Minecraft.
/// It is a MinecraftInstance so the instance windows, worlds, screenshots and launch machinery keep working, but it never
/// resolves Java components: it starts horizon-client from a verified Horizon build, prepared from the owner's own
/// Minecraft files. instance.cfg: InstanceType=Horizon, HorizonBuild=<tag> (empty: the newest build).
class HorizonInstance : public MinecraftInstance {
    Q_OBJECT
   public:
    static constexpr auto TypeName = "Horizon";
    static constexpr auto GroupName = "Horizon";

    HorizonInstance(SettingsObject* globalSettings, std::unique_ptr<SettingsObject> settings, const QString& rootDir);
    ~HorizonInstance() override = default;

    void loadSpecificSettings() override;
    QString typeName() const override;
    QSet<QString> traits() const override { return {}; }
    bool canExport() const override { return false; }
    void populateLaunchMenu(QMenu* menu) override;
    QString modsRoot() const override;
    QStringList getLogFileSearchPaths() override;
    QString getStatusbarDescription() override;
    QList<Task::Ptr> createUpdateTask() override { return {}; }
    LaunchTask* createLaunchTask(AuthSessionPtr session, MinecraftTarget::Ptr targetToJoin) override;
    QStringList verboseDescription(AuthSessionPtr session, MinecraftTarget::Ptr targetToJoin) override;
    QMap<QString, QString> getVariables() override;

    /// The build this instance asked for: a tag, or empty for the newest.
    QString wantedBuild();
    /// The build it played last (shown in the status bar).
    QString lastBuild();
    void setLastBuild(const QString& tag);

    /// Whether `session` may start Horizon: a Microsoft account that owns Minecraft: Java Edition (Horizon's own condition).
    static bool sessionMayPlay(const AuthSessionPtr& session, QString* why);
};
