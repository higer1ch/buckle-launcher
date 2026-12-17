#pragma once

#include <QString>
#include <memory>

#include "LaunchMode.h"

class MinecraftAccount;

struct AuthSession {
    bool MakeOffline(QString offline_playername);
    void MakeDemo(QString name, QString uuid);

    QString serializeUserProperties();

    // combined session ID
    QString session;
    // volatile auth token
    QString access_token;
    // profile name
    QString player_name;
    // profile ID
    QString uuid;
    // 'msa' or 'offline', depending on account type
    QString user_type;
    // the actual launch mode for this session
    LaunchMode launchMode;
    // settings & account type allow for Ely.by patch?
    bool wantsElyPatch = false;
    // the account's real type ("msa", "ely", "offline"; user_type says "msa" for Ely.by too) and whether
    // Microsoft confirmed it owns Minecraft: Java Edition. Horizon instances only start for such an owner.
    QString accountKind;
    bool ownsMinecraft = false;
};

using AuthSessionPtr = std::shared_ptr<AuthSession>;
