// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <QWidget>

#include "pc2.h"

class QFormLayout;
class QTableWidget;
class QPushButton;

// Edits a list of "key: value" details: a labelled field for each standard key,
// and a table for custom ones.
class PropForm : public QWidget {
    Q_OBJECT
public:
    enum Type { Text, Colour, Choice, Editable };
    struct Field { const char* key; QString label; Type type = Text; QString hint; QStringList choices; };

    explicit PropForm(const QList<Field>& fields, QWidget* parent = nullptr);
    void setProps(const std::vector<pc2::Prop>& props);
signals:
    void changed(const std::vector<pc2::Prop>& props);   // by the user
private:
    QString value(int field) const;
    void setValue(int field, const QString& text);
    void emitIfChanged();
    std::vector<pc2::Prop> props() const;
    void addRow(const QString& key, const QString& value);

    QList<Field> fields_;
    QList<QWidget*> editors_;
    QTableWidget* table_;
    std::vector<pc2::Prop> base_;
    bool filling_ = false;
};
