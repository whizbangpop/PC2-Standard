// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
#include "propform.h"

#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>

#include "session.h"
#include "widgets.h"

using namespace pc2;

PropForm::PropForm(const QList<Field>& fields, QWidget* parent) : QWidget(parent), fields_(fields) {
    auto* rows = new QVBoxLayout(this);
    rows->setContentsMargins(0, 0, 0, 0);
    auto* form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    rows->addLayout(form);
    for (const Field& f : fields_) {
        QWidget* w = nullptr;
        if (f.type == Text) {
            auto* e = new QLineEdit;
            e->setPlaceholderText(f.hint);
            connect(e, &QLineEdit::editingFinished, this, &PropForm::emitIfChanged);
            w = e;
        } else if (f.type == Colour) {
            auto* e = new ColourBox;
            connect(e, &ColourBox::colourChanged, this, &PropForm::emitIfChanged);
            w = e;
        } else {
            auto* e = new QComboBox;
            e->addItems(f.choices);
            connect(e, &QComboBox::activated, this, &PropForm::emitIfChanged);
            if (f.type == Editable) {
                e->setEditable(true);
                e->setInsertPolicy(QComboBox::NoInsert);
                e->lineEdit()->setPlaceholderText(f.hint);
                connect(e->lineEdit(), &QLineEdit::editingFinished, this, &PropForm::emitIfChanged);
            }
            w = e;
        }
        w->setObjectName(f.key);
        w->setToolTip(f.hint);
        editors_ << w;
        form->addRow(f.label + ":", w);
    }
    auto* box = new QGroupBox("Custom details");
    rows->addWidget(box, 1);
    auto* in = new QHBoxLayout(box);
    table_ = new QTableWidget(0, 2);
    table_->setHorizontalHeaderLabels({"Key", "Value"});
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->setColumnWidth(0, 150);
    table_->verticalHeader()->hide();
    table_->verticalHeader()->setDefaultSectionSize(fontMetrics().height() + 8);
    table_->setMinimumHeight(70);
    in->addWidget(table_, 1);
    auto* buttons = new QVBoxLayout;
    in->addLayout(buttons);
    auto* add = new QPushButton("Add");
    auto* remove = new QPushButton("Remove");
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addStretch();
    connect(add, &QPushButton::clicked, this, [this] {
        filling_ = true;
        addRow("x-", "");
        filling_ = false;
        table_->setCurrentCell(table_->rowCount() - 1, 0);
        table_->editItem(table_->currentItem());
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        if (table_->currentRow() < 0) return;
        table_->removeRow(table_->currentRow());
        emitIfChanged();
    });
    connect(table_, &QTableWidget::itemChanged, this, [this] { if (!filling_) emitIfChanged(); });
}

void PropForm::addRow(const QString& key, const QString& value) {
    const int r = table_->rowCount();
    table_->insertRow(r);
    table_->setItem(r, 0, new QTableWidgetItem(key));
    table_->setItem(r, 1, new QTableWidgetItem(value));
}

QString PropForm::value(int i) const {
    if (auto* e = qobject_cast<QLineEdit*>(editors_[i])) return e->text();
    if (auto* e = qobject_cast<ColourBox*>(editors_[i])) return e->colour();
    return static_cast<QComboBox*>(editors_[i])->currentText();
}

void PropForm::setValue(int i, const QString& text) {
    if (auto* e = qobject_cast<QLineEdit*>(editors_[i])) {
        if (e->text() != text) e->setText(text);
    } else if (auto* e = qobject_cast<ColourBox*>(editors_[i])) {
        e->setColour(text);
    } else {
        auto* box = static_cast<QComboBox*>(editors_[i]);
        if (fields_[i].type == Editable) box->setEditText(text);
        else box->setCurrentIndex(std::max(0, box->findText(text == "center" ? "centre" : text)));
    }
}

void PropForm::setProps(const std::vector<Prop>& props) {
    filling_ = true;
    base_ = props;
    for (int i = 0; i < fields_.size(); ++i) {
        auto it = std::find_if(props.begin(), props.end(), [&](const Prop& p) { return p.key == fields_[i].key; });
        setValue(i, it == props.end() ? QString() : qs(it->value));
    }
    // Rows still being typed (no value yet) stay.
    QStringList unfinished;
    for (int r = 0; r < table_->rowCount(); ++r)
        if (isAncestorOf(focusWidget()) && table_->item(r, 1)->text().trimmed().isEmpty()) unfinished << table_->item(r, 0)->text();
    table_->setRowCount(0);
    for (const Prop& p : props)
        if (std::none_of(fields_.begin(), fields_.end(), [&](const Field& f) { return p.key == f.key; }))
            addRow(qs(p.key), qs(p.value));
    for (const QString& key : unfinished) addRow(key, "");
    filling_ = false;
}

std::vector<Prop> PropForm::props() const {
    std::vector<Prop> now;   // what the controls say
    auto add = [&](const std::string& key, const QString& text) {
        Prop p;
        p.key = key;
        p.value = cleanLine(text.toStdString());
        if (!p.value.empty()) now.push_back(p);
    };
    for (int i = 0; i < fields_.size(); ++i) {
        const bool given = std::any_of(base_.begin(), base_.end(), [&](const Prop& p) { return p.key == fields_[i].key; });
        // A choice left on its first (default) value need not be written.
        if (fields_[i].type == Choice && !given && value(i) == fields_[i].choices.value(0)) continue;
        add(fields_[i].key, value(i));
    }
    for (int r = 0; r < table_->rowCount(); ++r) {
        std::string key;
        for (QChar c : table_->item(r, 0)->text().trimmed().toLower())
            key += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c.toLatin1() : '-';
        // Keys that came from the file stay as they are, even if they are not standard.
        const bool known = std::any_of(base_.begin(), base_.end(), [&](const Prop& p) { return p.key == key; });
        if (!known && key.compare(0, 2, "x-") != 0) key = "x-" + key;
        if (key == "x-") key = "x-detail";
        const std::string stem = key;
        for (int n = 2; std::any_of(now.begin(), now.end(), [&](const Prop& p) { return p.key == key; }); ++n)
            key = stem + "-" + std::to_string(n);
        add(key, table_->item(r, 1)->text());
    }
    // Keep the file's order and comments.
    std::vector<Prop> out;
    for (const Prop& b : base_)
        for (const Prop& p : now)
            if (p.key == b.key && !p.value.empty()) {
                Prop q = b;
                q.value = p.value;
                out.push_back(q);
            }
    for (const Prop& p : now)
        if (std::none_of(base_.begin(), base_.end(), [&](const Prop& b) { return b.key == p.key; })) out.push_back(p);
    return out;
}

void PropForm::emitIfChanged() {
    if (filling_) return;
    std::vector<Prop> next = props();
    const bool same = next.size() == base_.size()
                      && std::equal(next.begin(), next.end(), base_.begin(),
                                    [](const Prop& a, const Prop& b) { return a.key == b.key && a.value == b.value; });
    if (same) return;
    base_ = next;
    emit changed(next);
}
