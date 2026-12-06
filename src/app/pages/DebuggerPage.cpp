#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QScrollArea>
#include <QVBoxLayout>

#include "../kit/IconData.h"
#include "../kit/Theme.h"
#include "Pages.h"

namespace pb::app {

namespace {
QString hex4(quint16 v) {
    return QStringLiteral("$%1").arg(v, 4, 16, QLatin1Char('0')).toUpper();
}
QString hex2(quint8 v) {
    return QStringLiteral("%1").arg(v, 2, 16, QLatin1Char('0')).toUpper();
}

std::optional<quint16> parseAddress(QString text) {
    text = text.trimmed().remove('$');
    if (text.startsWith("0x", Qt::CaseInsensitive)) text = text.mid(2);
    bool ok = false;
    const auto value = text.toUInt(&ok, 16);
    if (!ok || value > 0xFFFF || text.isEmpty()) return std::nullopt;
    return static_cast<quint16>(value);
}

QTableWidget* table(int columns, const QStringList& headers) {
    auto* t = new QTableWidget(0, columns);
    t->setHorizontalHeaderLabels(headers);
    t->verticalHeader()->hide();
    t->setShowGrid(false);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setFocusPolicy(Qt::StrongFocus);
    t->verticalHeader()->setDefaultSectionSize(24);
    t->horizontalHeader()->setHighlightSections(false);
    t->setProperty("role", "mono");
    t->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    return t;
}
}  // namespace

DebuggerPage::DebuggerPage(QWidget* parent) : QWidget(parent) {
    setObjectName("page");
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 24, 28, 24);
    root->setSpacing(16);

    auto* header = new QHBoxLayout();
    auto* titles = new QVBoxLayout();
    titles->setSpacing(4);
    titles->addWidget(label(tr("Debugger"), "title"));
    status_ = label(tr("Load a game, then pause to inspect it."), "muted");
    status_->setWordWrap(true);
    titles->addWidget(status_);
    header->addLayout(titles, 1);
    run_ = button(tr("Pause"), icons::Pause, "filled");
    run_->setToolTip(tr("Run or pause (F9)"));
    auto* step = button(tr("Step"), icons::ArrowStepIn, "tonal");
    step->setToolTip(tr("Step one instruction (F7)"));
    auto* over = button(tr("Over"), icons::ArrowStepOver, "tonal");
    over->setToolTip(tr("Step over calls (F8)"));
    auto* out = button(tr("Out"), icons::ArrowStepOut, "tonal");
    out->setToolTip(tr("Run until the current routine returns (Shift+F8)"));
    auto* frame = button(tr("Frame"), icons::Next, "tonal");
    frame->setToolTip(tr("Run one frame (F6)"));
    for (auto* b : {run_, step, over, out, frame}) header->addWidget(b, 0, Qt::AlignBottom);
    root->addLayout(header);

    auto* body = new QGridLayout();
    body->setHorizontalSpacing(16);
    body->setVerticalSpacing(16);
    body->setColumnStretch(0, 3);
    body->setColumnStretch(1, 2);

    disasm_ = table(4, {QString(), tr("Address"), tr("Bytes"), tr("Instruction")});
    disasm_->setColumnWidth(0, 28);
    disasm_->setColumnWidth(1, 80);
    disasm_->setColumnWidth(2, 100);
    disasm_->horizontalHeader()->setStretchLastSection(true);
    disasm_->setAccessibleName(tr("Disassembly. Double-click a line to toggle a breakpoint."));
    auto* swBreak = new QCheckBox(tr("Break on LD B,B"));
    swBreak->setToolTip(tr("Treat LD B,B as a breakpoint, a convention used by homebrew and test ROMs."));
    body->addWidget(cardWithTitle(tr("Disassembly"), disasm_, swBreak), 0, 0, 2, 1);

    memoryAddress_ = new QLineEdit(QStringLiteral("C000"));
    memoryAddress_->setMaximumWidth(90);
    memoryAddress_->setAccessibleName(tr("Memory address"));
    memory_ = table(17, {});
    QStringList memHeaders{tr("Addr")};
    for (int i = 0; i < 16; ++i) memHeaders << QStringLiteral("%1").arg(i, 1, 16).toUpper();
    memory_->setHorizontalHeaderLabels(memHeaders);
    memory_->setColumnWidth(0, 56);
    memory_->horizontalHeader()->setMinimumSectionSize(22);
    for (int i = 1; i < 17; ++i) memory_->horizontalHeader()->setSectionResizeMode(i, QHeaderView::Stretch);
    memory_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    memory_->setMinimumHeight(220);
    body->addWidget(cardWithTitle(tr("Memory"), memory_, memoryAddress_), 2, 0);

    auto* side = new QWidget();
    auto* sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(0, 0, 0, 0);
    sideLayout->setSpacing(16);
    auto* regBody = new QWidget();
    auto* regLayout = new QVBoxLayout(regBody);
    regLayout->setContentsMargins(0, 0, 0, 0);
    registers_ = label(QString(), "mono");
    registers_->setTextFormat(Qt::RichText);
    flags_ = label(QString());
    flags_->setTextFormat(Qt::RichText);
    regLayout->addWidget(registers_);
    regLayout->addWidget(flags_);
    sideLayout->addWidget(cardWithTitle(tr("Registers"), regBody));

    auto makePointList = [&](const QString& title, QListWidget*& list, QLineEdit*& field, const QString& placeholder) {
        auto* w = new QWidget();
        auto* l = new QVBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        list = new QListWidget();
        list->setMaximumHeight(80);
        list->setProperty("role", "mono");
        field = new QLineEdit();
        field->setPlaceholderText(placeholder);
        field->setAccessibleName(placeholder);
        l->addWidget(field);
        l->addWidget(list);
        sideLayout->addWidget(cardWithTitle(title, w));
    };
    makePointList(tr("Breakpoints"), breakpoints_, addBreak_, tr("Add address, e.g. 0150"));
    makePointList(tr("Watchpoints"), watchpoints_, addWatch_, tr("Watch address, e.g. FF40"));
    serial_ = new QPlainTextEdit();
    serial_->setReadOnly(true);
    serial_->setProperty("role", "mono");
    serial_->setMaximumHeight(90);
    serial_->setPlaceholderText(tr("Bytes the game sends over the link cable appear here."));
    sideLayout->addWidget(cardWithTitle(tr("Serial output"), serial_));
    sideLayout->addStretch();
    auto* scroll = new QScrollArea();
    scroll->setWidget(side);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    body->addWidget(scroll, 0, 1, 3, 1);
    body->setRowStretch(0, 1);
    body->setRowStretch(1, 1);
    root->addLayout(body, 1);

    connect(run_, &QPushButton::clicked, this, &DebuggerPage::runToggled);
    connect(step, &QPushButton::clicked, this, &DebuggerPage::stepRequested);
    connect(over, &QPushButton::clicked, this, &DebuggerPage::stepOverRequested);
    connect(out, &QPushButton::clicked, this, &DebuggerPage::stepOutRequested);
    connect(frame, &QPushButton::clicked, this, &DebuggerPage::frameRequested);
    connect(swBreak, &QCheckBox::toggled, this, &DebuggerPage::softwareBreakChanged);
    connect(disasm_, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (row >= 0 && row < last_.disasm.size()) emit breakpointToggled(last_.disasm[row].address);
    });
    connect(memoryAddress_, &QLineEdit::returnPressed, this, [this] {
        if (auto a = parseAddress(memoryAddress_->text())) emit memoryRequested(*a);
    });
    connect(addBreak_, &QLineEdit::returnPressed, this, [this] {
        if (auto a = parseAddress(addBreak_->text())) {
            if (!last_.breakpoints.contains(*a)) emit breakpointToggled(*a);
            addBreak_->clear();
        }
    });
    connect(addWatch_, &QLineEdit::returnPressed, this, [this] {
        if (auto a = parseAddress(addWatch_->text())) {
            emit watchpointChanged(*a, true);
            addWatch_->clear();
        }
    });
    connect(breakpoints_, &QListWidget::itemActivated, this,
            [this](QListWidgetItem* item) { emit breakpointToggled(static_cast<quint16>(item->data(Qt::UserRole).toUInt())); });
    connect(watchpoints_, &QListWidget::itemActivated, this,
            [this](QListWidgetItem* item) { emit watchpointChanged(static_cast<quint16>(item->data(Qt::UserRole).toUInt()), false); });
}

void DebuggerPage::setSnapshot(const DebugSnapshot& s) {
    last_ = s;
    auto& theme = ThemeManager::instance();
    run_->setText(s.paused ? tr("Run") : tr("Pause"));
    run_->setProperty("iconPath", QString::fromLatin1(s.paused ? icons::Play : icons::Pause));
    refreshIcons(this);
    status_->setText(s.paused ? (s.stopReason.isEmpty() ? tr("Paused.") : s.stopReason) +
                                    tr("  ·  frame %1 · %2 cycles").arg(s.frames).arg(s.cycles)
                              : tr("Running. Pause or hit a breakpoint to inspect the CPU."));

    const auto& r = s.regs;
    registers_->setText(QStringLiteral("<table cellspacing='6'>"
                                       "<tr><td>AF</td><td><b>%1</b></td><td>BC</td><td><b>%2</b></td></tr>"
                                       "<tr><td>DE</td><td><b>%3</b></td><td>HL</td><td><b>%4</b></td></tr>"
                                       "<tr><td>SP</td><td><b>%5</b></td><td>PC</td><td><b>%6</b></td></tr>"
                                       "<tr><td>LY</td><td><b>%7</b></td><td>Mode</td><td><b>%8</b></td></tr>"
                                       "<tr><td>IE</td><td><b>%9</b></td><td>IF</td><td><b>%10</b></td></tr></table>")
                            .arg(hex4(r.af()), hex4(r.bc()), hex4(r.de()), hex4(r.hl()), hex4(r.sp), hex4(r.pc))
                            .arg(s.ly)
                            .arg(s.mode)
                            .arg(hex2(s.ie), hex2(static_cast<quint8>(s.iflag & 0x1F))));
    const auto on = theme.color("primary-container").name();
    const auto onText = theme.color("on-primary-container").name();
    const auto off = theme.color("surface-container-high").name();
    const auto offText = theme.color("on-surface-variant").name();
    auto chip = [&](const QString& name, bool value) {
        return QStringLiteral("<span style='background:%1;color:%2;'>&nbsp;%3 %4&nbsp;</span>&nbsp;")
            .arg(value ? on : off, value ? onText : offText, name, value ? QStringLiteral("on") : QStringLiteral("off"));
    };
    flags_->setText(chip("Z", r.f & 0x80) + chip("N", r.f & 0x40) + chip("H", r.f & 0x20) + chip("C", r.f & 0x10) +
                    QStringLiteral("<br/><br/>") + chip("IME", s.ime) + chip("HALT", s.halted) + chip("LOCK", s.locked));

    disasm_->setRowCount(static_cast<int>(s.disasm.size()));
    const auto bpColor = theme.color("danger");
    for (int i = 0; i < s.disasm.size(); ++i) {
        const auto& line = s.disasm[i];
        const bool bp = s.breakpoints.contains(line.address);
        auto* mark = new QTableWidgetItem(bp ? QStringLiteral("●") : QString());
        mark->setForeground(bpColor);
        mark->setTextAlignment(Qt::AlignCenter);
        mark->setToolTip(bp ? tr("Breakpoint") : QString());
        disasm_->setItem(i, 0, mark);
        disasm_->setItem(i, 1, new QTableWidgetItem(hex4(line.address)));
        disasm_->setItem(i, 2, new QTableWidgetItem(line.bytes));
        disasm_->setItem(i, 3, new QTableWidgetItem(line.text));
        if (line.address == r.pc) {
            disasm_->item(i, 3)->setText(QStringLiteral("▶ ") + line.text);
            disasm_->selectRow(i);
            disasm_->scrollToItem(disasm_->item(i, 1), QAbstractItemView::PositionAtCenter);
        }
    }

    memory_->setRowCount(16);
    for (int row = 0; row < 16; ++row) {
        memory_->setItem(row, 0, new QTableWidgetItem(hex4(static_cast<quint16>(s.memoryAddress + row * 16)).mid(1)));
        memory_->item(row, 0)->setForeground(theme.color("on-surface-variant"));
        for (int col = 0; col < 16; ++col) {
            const auto index = row * 16 + col;
            auto* item = new QTableWidgetItem(index < s.memory.size() ? hex2(static_cast<quint8>(s.memory[index])) : QString());
            item->setTextAlignment(Qt::AlignCenter);
            memory_->setItem(row, col + 1, item);
        }
    }
    if (!memoryAddress_->hasFocus()) memoryAddress_->setText(hex4(s.memoryAddress).mid(1));

    breakpoints_->clear();
    for (auto b : s.breakpoints) {
        auto* item = new QListWidgetItem(hex4(b) + tr("   (double-click to remove)"));
        item->setData(Qt::UserRole, b);
        breakpoints_->addItem(item);
    }
    watchpoints_->clear();
    for (auto w : s.watchpoints) {
        auto* item = new QListWidgetItem(hex4(w) + tr("   (double-click to remove)"));
        item->setData(Qt::UserRole, w);
        watchpoints_->addItem(item);
    }
    if (serial_->toPlainText() != s.serial) serial_->setPlainText(s.serial);
}

}  // namespace pb::app
