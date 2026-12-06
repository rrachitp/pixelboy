#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QVBoxLayout>

#include "../kit/IconData.h"
#include "../kit/Theme.h"
#include "Pages.h"

namespace pb::app {

namespace {
QImage tileImage(const QByteArray& vram, int tileIndex, quint8 palette, const std::array<QRgb, 4>& colors, bool transparentZero = false) {
    QImage img(8, 8, QImage::Format_ARGB32);
    const int base = tileIndex * 16;
    for (int y = 0; y < 8; ++y) {
        const auto lo = static_cast<quint8>(vram[base + y * 2]);
        const auto hi = static_cast<quint8>(vram[base + y * 2 + 1]);
        for (int x = 0; x < 8; ++x) {
            const int idx = ((lo >> (7 - x)) & 1) | (((hi >> (7 - x)) & 1) << 1);
            const auto shade = static_cast<std::size_t>((palette >> (idx * 2)) & 3);
            img.setPixel(x, y, transparentZero && idx == 0 ? 0 : colors[shade]);
        }
    }
    return img;
}
}  // namespace

VideoPage::VideoPage(QWidget* parent) : QWidget(parent) {
    setObjectName("page");
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea();
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* content = new QWidget();
    content->setObjectName("page");
    scroll->setWidget(content);
    outer->addWidget(scroll);
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(28, 24, 28, 24);
    root->setSpacing(16);
    root->addWidget(label(tr("Video memory"), "title"));
    registers_ = label(tr("Load a game to see its tiles, maps and sprites."), "muted");
    root->addWidget(registers_);

    grid_ = new QGridLayout();
    grid_->setSpacing(16);
    tiles_ = new QLabel();
    tiles_->setAlignment(Qt::AlignCenter);
    tiles_->setMinimumSize(256, 384);
    tiles_->setAccessibleName(tr("Tile data, 384 tiles"));
    map_ = new QLabel();
    map_->setAlignment(Qt::AlignCenter);
    map_->setMinimumSize(256, 256);
    map_->setAccessibleName(tr("Background map with the visible area outlined"));
    oam_ = new QTableWidget(40, 6);
    oam_->setHorizontalHeaderLabels({tr("#"), tr("Sprite"), tr("X"), tr("Y"), tr("Tile"), tr("Flags")});
    oam_->verticalHeader()->hide();
    oam_->setShowGrid(false);
    oam_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    oam_->verticalHeader()->setDefaultSectionSize(30);
    oam_->setIconSize(QSize(24, 24));
    oam_->horizontalHeader()->setStretchLastSection(true);
    oam_->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    for (int c = 0; c < 5; ++c) oam_->setColumnWidth(c, c == 1 ? 60 : 50);
    oam_->setMinimumWidth(320);
    oam_->setMinimumHeight(360);
    tilesCard_ = cardWithTitle(tr("Tiles"), tiles_);
    mapCard_ = cardWithTitle(tr("Background map"), map_);
    oamCard_ = cardWithTitle(tr("Sprites (OAM)"), oam_);
    root->addLayout(grid_, 1);
    arrange(true);
}

void VideoPage::arrange(bool wide) {
    if (arranged_ == static_cast<int>(wide)) return;
    arranged_ = static_cast<int>(wide);
    for (auto* w : {tilesCard_, mapCard_, oamCard_}) grid_->removeWidget(w);
    grid_->addWidget(tilesCard_, 0, 0);
    grid_->addWidget(mapCard_, 0, 1);
    if (wide) {
        grid_->addWidget(oamCard_, 0, 2);
        grid_->setColumnStretch(2, 1);
    } else {
        grid_->addWidget(oamCard_, 1, 0, 1, 2);
        grid_->setColumnStretch(2, 0);
    }
}

void VideoPage::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    arrange(width() >= 1200);
}

void VideoPage::setSnapshot(const VideoSnapshot& v, const std::array<QRgb, 4>& palette) {
    if (v.vram.size() < 0x2000 || v.oam.size() < 0xA0) return;
    registers_->setText(tr("LCDC $%1 · SCX %2 · SCY %3 · WX %4 · WY %5 · BGP $%6 · OBP0 $%7 · OBP1 $%8")
                            .arg(v.lcdc, 2, 16, QLatin1Char('0'))
                            .arg(v.scx)
                            .arg(v.scy)
                            .arg(v.wx)
                            .arg(v.wy)
                            .arg(v.bgp, 2, 16, QLatin1Char('0'))
                            .arg(v.obp0, 2, 16, QLatin1Char('0'))
                            .arg(v.obp1, 2, 16, QLatin1Char('0'))
                            .toUpper()
                            .replace("SCX", "SCX"));

    QImage sheet(128, 192, QImage::Format_ARGB32);
    sheet.fill(palette[0]);
    QPainter tp(&sheet);
    for (int t = 0; t < 384; ++t) tp.drawImage((t % 16) * 8, (t / 16) * 8, tileImage(v.vram, t, 0xE4, palette));
    tp.end();
    tiles_->setPixmap(QPixmap::fromImage(sheet.scaled(256, 384, Qt::IgnoreAspectRatio, Qt::FastTransformation)));

    QImage map(256, 256, QImage::Format_ARGB32);
    QPainter mp(&map);
    const int mapBase = (v.lcdc & 0x08) != 0 ? 0x1C00 : 0x1800;
    const bool unsignedTiles = (v.lcdc & 0x10) != 0;
    for (int i = 0; i < 1024; ++i) {
        const auto raw = static_cast<quint8>(v.vram[mapBase + i]);
        const int tile = unsignedTiles ? raw : 256 + static_cast<qint8>(raw);
        mp.drawImage((i % 32) * 8, (i / 32) * 8, tileImage(v.vram, tile, v.bgp, palette));
    }
    mp.setPen(QPen(ThemeManager::instance().color("danger"), 1));
    for (int dx : {0, -256}) {
        for (int dy : {0, -256}) mp.drawRect(v.scx + dx, v.scy + dy, 159, 143);
    }
    mp.end();
    map_->setPixmap(QPixmap::fromImage(map));

    for (int i = 0; i < 40; ++i) {
        const auto y = static_cast<quint8>(v.oam[i * 4]);
        const auto x = static_cast<quint8>(v.oam[i * 4 + 1]);
        const auto tile = static_cast<quint8>(v.oam[i * 4 + 2]);
        const auto flags = static_cast<quint8>(v.oam[i * 4 + 3]);
        QStringList f;
        if (flags & 0x80) f << tr("behind BG");
        if (flags & 0x40) f << tr("Y flip");
        if (flags & 0x20) f << tr("X flip");
        f << ((flags & 0x10) ? QStringLiteral("OBP1") : QStringLiteral("OBP0"));
        auto* preview = new QTableWidgetItem();
        preview->setIcon(
            QIcon(QPixmap::fromImage(tileImage(v.vram, tile, (flags & 0x10) ? v.obp1 : v.obp0, palette, true).scaled(24, 24))));
        oam_->setItem(i, 0, new QTableWidgetItem(QString::number(i)));
        oam_->setItem(i, 1, preview);
        oam_->setItem(i, 2, new QTableWidgetItem(QString::number(x)));
        oam_->setItem(i, 3, new QTableWidgetItem(QString::number(y)));
        oam_->setItem(i, 4, new QTableWidgetItem(QStringLiteral("$%1").arg(tile, 2, 16, QLatin1Char('0')).toUpper()));
        oam_->setItem(i, 5, new QTableWidgetItem(f.join(", ")));
        const bool visible = y > 0 && y < 160 && x > 0 && x < 168;
        for (int c = 0; c < 6; ++c) {
            if (auto* item = oam_->item(i, c))
                item->setForeground(visible ? ThemeManager::instance().color("on-surface") : ThemeManager::instance().color("outline"));
        }
    }
}

ScopeWidget::ScopeWidget(int channel, QWidget* parent) : QWidget(parent), channel_(channel) {
    setMinimumHeight(96);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void ScopeWidget::setSamples(const QVector<float>& samples) {
    samples_ = samples;
    update();
}

void ScopeWidget::paintEvent(QPaintEvent*) {
    auto& theme = ThemeManager::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = rect().adjusted(2, 2, -2, -2);
    p.setPen(QPen(theme.color("outline-variant"), 1, Qt::DashLine));
    p.drawLine(QPointF(r.left(), r.center().y()), QPointF(r.right(), r.center().y()));
    if (samples_.size() < 2) return;
    QPainterPath path;
    for (int i = 0; i < samples_.size(); ++i) {
        const double x = r.left() + r.width() * i / static_cast<double>(samples_.size() - 1);
        const double y = r.center().y() - static_cast<double>(samples_[i]) * r.height() * 0.45;
        if (i == 0)
            path.moveTo(x, y);
        else
            path.lineTo(x, y);
    }
    p.setPen(QPen(theme.color(QStringLiteral("series%1").arg(channel_)), 2));
    p.drawPath(path);
}

AudioPage::AudioPage(AppSettings& settings, QWidget* parent) : QWidget(parent) {
    setObjectName("page");
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 24, 28, 24);
    root->setSpacing(16);
    root->addWidget(label(tr("Audio"), "title"));
    status_ = label(tr("Four sound channels, shown as they play. Mute any of them to hear the others."), "muted");
    status_->setWordWrap(true);
    root->addWidget(status_);
    auto* grid = new QGridLayout();
    grid->setSpacing(16);
    const QStringList names = {tr("Pulse 1 (with sweep)"), tr("Pulse 2"), tr("Wave"), tr("Noise")};
    for (int c = 0; c < 4; ++c) {
        scopes_[static_cast<std::size_t>(c)] = new ScopeWidget(c);
        auto* mute = new QCheckBox(tr("Mute"));
        mute->setAccessibleName(tr("Mute %1").arg(names[c]));
        connect(mute, &QCheckBox::toggled, this, [this, c](bool on) { emit muteChanged(c, on); });
        grid->addWidget(cardWithTitle(names[c], scopes_[static_cast<std::size_t>(c)], mute), c / 2, c % 2);
    }
    root->addLayout(grid, 1);
    auto* volumeRow = new QWidget();
    auto* vl = new QHBoxLayout(volumeRow);
    vl->setContentsMargins(0, 0, 0, 0);
    auto* slider = new QSlider(Qt::Horizontal);
    slider->setRange(0, 100);
    slider->setValue(settings.volume);
    slider->setAccessibleName(tr("Master volume"));
    auto* value = label(QStringLiteral("%1%").arg(settings.volume));
    value->setMinimumWidth(44);
    vl->addWidget(slider, 1);
    vl->addWidget(value);
    connect(slider, &QSlider::valueChanged, this, [this, value, &settings](int v) {
        value->setText(QStringLiteral("%1%").arg(v));
        settings.volume = v;
        emit volumeChanged(v);
    });
    root->addWidget(cardWithTitle(tr("Master volume"), volumeRow));
}

void AudioPage::setScope(const QVector<float>& samples) {
    if (samples.size() < 4 * Apu::ScopeLength) return;
    for (int c = 0; c < 4; ++c) scopes_[static_cast<std::size_t>(c)]->setSamples(samples.mid(c * Apu::ScopeLength, Apu::ScopeLength));
}

void AudioPage::setAudioAvailable(bool available) {
    if (!available)
        status_->setText(tr("No audio output device was found, so sound is muted. The scopes still show what each channel is playing."));
}

}  // namespace pb::app
