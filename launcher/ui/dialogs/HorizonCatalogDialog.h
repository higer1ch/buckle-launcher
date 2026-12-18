// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QDialog>

#include "horizon/HorizonCatalog.h"

class MinecraftInstance;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTextBrowser;

/// Horizon's mod registry (horizon-rust/horizon-mods), read from the signed, verified index:
/// search mods, shader packs and resource packs and install them into one Horizon instance.
class HorizonCatalogDialog : public QDialog {
    Q_OBJECT
   public:
    /// `kind`: the section to open with: "mod", "shader" or "resourcepack"
    explicit HorizonCatalogDialog(MinecraftInstance* instance, QWidget* parent = nullptr, const QString& kind = "mod");

    /// for the new instance page: the loaded index, or nothing if loading failed
    static std::optional<Horizon::Catalog::Index> loadIndex(QWidget* parent);

   private slots:
    void filter();
    void selected();
    void install();

   private:
    const Horizon::Catalog::Project* current() const;
    QStringList kindsShown() const;

    MinecraftInstance* m_instance;
    std::optional<Horizon::Catalog::Index> m_index;
    QString m_gameVersion;

    QComboBox* m_kind;
    QLineEdit* m_search;
    QCheckBox* m_all;
    QListWidget* m_list;
    QTextBrowser* m_details;
    QComboBox* m_version;
    QLabel* m_status;
    QPushButton* m_install;
};
