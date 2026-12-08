/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "folderstatusdelegate.h"
#include "modern/theme/dialogstyle.h"
#include "modern/theme/folderrowpainter.h"
#include "modern/theme/settingsstyle.h"

#include <QApplication>
#include <QFileInfo>
#include <QImage>
#include <QMessageBox>
#include <QPainter>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace OCC::Modern;

class TestModernSettingsStyle : public QObject
{
    Q_OBJECT

    static int countPixelsNear(const QImage &image, const QColor &color)
    {
        auto count = 0;
        for (auto y = 0; y < image.height(); ++y) {
            for (auto x = 0; x < image.width(); ++x) {
                const auto pixel = image.pixelColor(x, y);
                if (qAbs(pixel.red() - color.red()) <= 2 && qAbs(pixel.green() - color.green()) <= 2 && qAbs(pixel.blue() - color.blue()) <= 2) {
                    ++count;
                }
            }
        }
        return count;
    }

    static QImage paintRow(const FolderRowPainter::RootFolderRow &row, const SettingsStyle::Palette &palette, int height)
    {
        auto image = QImage(QSize(600, height), QImage::Format_ARGB32);
        image.fill(palette.card);
        QPainter painter(&image);
        auto option = QStyleOptionViewItem{};
        option.rect = image.rect();
        option.font = QApplication::font();
        option.direction = Qt::LeftToRight;
        const auto optionsRect = OCC::FolderStatusDelegate::optionsButtonRect(option.rect, option.direction);
        FolderRowPainter::paintRootFolder(&painter, option, row, optionsRect, false, palette);
        painter.end();
        return image;
    }

private Q_SLOTS:
    void initTestCase()
    {
        Q_INIT_RESOURCE(modern);
    }

    void controlImagesAreWrittenInBothScales()
    {
        const auto palette = SettingsStyle::paletteFor(QApplication::palette(), QColor(u"#0082c9"_s));
        const auto images = SettingsStyle::controlImagesFor(palette);
        for (const auto &path : {images.chevronDown, images.chevronUp, images.checkmark, images.radioDot}) {
            QVERIFY2(QFileInfo::exists(path), qPrintable(path));
            const QString highDpiPath = path.chopped(4) + u"@2x.png"_s;
            QVERIFY2(QFileInfo::exists(highDpiPath), qPrintable(highDpiPath));
            QCOMPARE(QImage(highDpiPath).size(), QImage(path).size() * 2);
        }
    }

    void inputStyleSheetUsesAccentAndImages()
    {
        const auto palette = SettingsStyle::paletteFor(QApplication::palette(), QColor(u"#0082c9"_s));
        const auto images = SettingsStyle::controlImagesFor(palette);
        const auto styleSheet = SettingsStyle::inputStyleSheet(palette, images);
        QVERIFY(styleSheet.contains(u"rgba(0, 130, 201, 255)"_s));
        QVERIFY(styleSheet.contains(images.checkmark));
        QVERIFY(styleSheet.contains(u"QSpinBox::up-arrow"_s));

        // Without images the colors still apply, and no empty url() is written.
        const auto withoutImages = SettingsStyle::inputStyleSheet(palette, {});
        QVERIFY(withoutImages.contains(u"QCheckBox::indicator:checked"_s));
        QVERIFY(!withoutImages.contains(u"url("_s));
    }

    void dialogStyleSheetIsUnscoped()
    {
        const auto palette = SettingsStyle::paletteFor(QApplication::palette(), QColor(u"#0082c9"_s));
        const auto styleSheet = DialogStyle::styleSheet(palette, SettingsStyle::controlImagesFor(palette));
        QVERIFY(!styleSheet.contains(u"#Settings"_s));
        QVERIFY(styleSheet.contains(u"QPushButton:default"_s));
        QVERIFY(styleSheet.contains(u"QLineEdit:focus"_s));
    }

    void dialogStyleSkipsSettingsAndStylesOthers()
    {
        QDialog settings;
        settings.setObjectName(u"Settings"_s);
        DialogStyle::apply(&settings);
        QVERIFY(settings.styleSheet().isEmpty());

        QDialog other;
        DialogStyle::apply(&other);
        QVERIFY(!other.styleSheet().isEmpty());
    }

    void messageBoxGetsModernIcon()
    {
        QMessageBox box(QMessageBox::Warning, u"Title"_s, u"Text"_s);
        DialogStyle::apply(&box);
        QVERIFY(!box.iconPixmap().isNull());

        // Showing the box again keeps the warning icon instead of losing it to NoIcon.
        DialogStyle::apply(&box);
        QVERIFY(!box.iconPixmap().isNull());
    }

    void installGivesLinksTheAccentColor()
    {
        DialogStyle::applyLinkColor();
        const auto link = QApplication::palette().color(QPalette::Link);
        QVERIFY(link != QColor(Qt::blue));
        QCOMPARE(QApplication::palette().color(QPalette::LinkVisited), link);
    }

    void heightMatchesUpstreamDelegate()
    {
        const auto font = QApplication::font();
        auto aliasFont = font;
        aliasFont.setBold(true);
        aliasFont.setPointSize(font.pointSize() + 2);
        QCOMPARE(FolderRowPainter::rootFolderHeightWithoutMessages(font),
                 OCC::FolderStatusDelegate::rootFolderHeightWithoutErrors(QFontMetrics(font), QFontMetrics(aliasFont)));
    }

    void paintsProgressInAccentColor()
    {
        const auto palette = SettingsStyle::paletteFor(QApplication::palette(), QColor(u"#0082c9"_s));
        auto row = FolderRowPainter::RootFolderRow{};
        row.alias = u"Nextcloud"_s;
        row.localPath = u"C:/Users/Test/Nextcloud"_s;
        row.overallPercent = 50;
        row.overallProgress = u"Syncing"_s;
        row.itemProgress = u"file.txt"_s;

        const auto font = QApplication::font();
        const auto image = paintRow(row, palette, FolderRowPainter::rootFolderHeightWithoutMessages(font));
        QVERIFY(countPixelsNear(image, palette.accent) > 0);
    }

    void paintsErrorBoxBelowRow()
    {
        const auto palette = SettingsStyle::paletteFor(QApplication::palette(), QColor(u"#0082c9"_s));
        auto row = FolderRowPainter::RootFolderRow{};
        row.alias = u"Photos"_s;
        row.syncText = u"Synced"_s;
        row.localPath = u"C:/Users/Test/Photos"_s;
        row.errors = {u"The file is locked by another program."_s};

        const auto font = QApplication::font();
        const auto baseHeight = FolderRowPainter::rootFolderHeightWithoutMessages(font);
        const auto image = paintRow(row, palette, baseHeight + 6 * QFontMetrics(font).height());

        // Below the row itself something other than the card color is drawn: the tinted error box.
        const auto messageArea = image.copy(0, baseHeight, image.width(), image.height() - baseHeight);
        QVERIFY(countPixelsNear(messageArea, palette.card) < messageArea.width() * messageArea.height());
    }
};

QTEST_MAIN(TestModernSettingsStyle)
#include "testmodernsettingsstyle.moc"
