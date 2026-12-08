#include <QtTest>
#include <QTemporaryDir>
#include <QColorSpace>
#include <QImage>

#include "utils/ImageUtils.h"
#include "services/ImageInformation.h"

class tst_ImageUtils : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();

    void testGenerateThumbnailFromFile();
    void testGenerateThumbnailFromFile_invalidPath();
    void testGenerateThumbnailFromImage();
    void testGenerateThumbnailFromImage_null();
    void testGenerateThumbnailPreservesAspectRatio();
    void testGenerateThumbnailDoesNotUpscaleFromImage();
    void testGenerateThumbnailDoesNotUpscaleFromFile();

    void testScaleImage();
    void testScaleImage_null();
    void testScaleImage_preservesAspectRatio();

    void testIsValidImage();
    void testIsValidImage_invalidFile();
    void testIsValidImage_nonExistent();

    void testGetImageSize();
    void testGetImageSize_invalidFile();
    void imageInformationReadsExifAndHistogram();

    void testStripColorProfile_clearsTag();
    void testStripColorProfile_nullImageIsNoop();
    void testGenerateThumbnail_ignoreColorProfileStripsTag();
    void testGenerateThumbnail_keepsColorProfileByDefault();
    void testNormalizeRotationDegrees();
    void testRotateByRightAngle_cornersAndDimensions();
    void testRotateByRightAngle_preservesColorSpace();

private:
    QTemporaryDir m_tempDir;
    QString m_testImagePath;
    QString m_testImageWide;
};

void tst_ImageUtils::initTestCase()
{
    QVERIFY(m_tempDir.isValid());

    // Create a 100x100 test image
    m_testImagePath = m_tempDir.filePath("test_100x100.png");
    QImage img(100, 100, QImage::Format_ARGB32);
    img.fill(Qt::red);
    QVERIFY(img.save(m_testImagePath));

    // Create a 200x100 wide test image
    m_testImageWide = m_tempDir.filePath("test_200x100.png");
    QImage wideImg(200, 100, QImage::Format_ARGB32);
    wideImg.fill(Qt::blue);
    QVERIFY(wideImg.save(m_testImageWide));

    // Create a text file (not an image)
    QFile textFile(m_tempDir.filePath("not_image.txt"));
    QVERIFY(textFile.open(QIODevice::WriteOnly));
    textFile.write("not an image");
    textFile.close();
}

void tst_ImageUtils::testGenerateThumbnailFromFile()
{
    QImage thumb = ImageUtils::generateThumbnail(m_testImagePath, QSize(50, 50));
    QVERIFY(!thumb.isNull());
    QVERIFY(thumb.width() <= 50);
    QVERIFY(thumb.height() <= 50);
}

void tst_ImageUtils::testGenerateThumbnailFromFile_invalidPath()
{
    QImage thumb = ImageUtils::generateThumbnail("/nonexistent/path.png", QSize(50, 50));
    QVERIFY(thumb.isNull());
}

void tst_ImageUtils::testGenerateThumbnailFromImage()
{
    QImage source(100, 100, QImage::Format_ARGB32);
    source.fill(Qt::green);

    QImage thumb = ImageUtils::generateThumbnail(source, QSize(50, 50));
    QVERIFY(!thumb.isNull());
    QVERIFY(thumb.width() <= 50);
    QVERIFY(thumb.height() <= 50);
}

void tst_ImageUtils::testGenerateThumbnailFromImage_null()
{
    QImage thumb = ImageUtils::generateThumbnail(QImage(), QSize(50, 50));
    QVERIFY(thumb.isNull());
}

void tst_ImageUtils::testGenerateThumbnailPreservesAspectRatio()
{
    QImage thumb = ImageUtils::generateThumbnail(m_testImageWide, QSize(100, 100));
    QVERIFY(!thumb.isNull());
    // 200x100 scaled to fit 100x100 should be 100x50
    QCOMPARE(thumb.width(), 100);
    QCOMPARE(thumb.height(), 50);
}

void tst_ImageUtils::testGenerateThumbnailDoesNotUpscaleFromImage()
{
    // A source smaller than the thumbnail box must be returned at its native
    // size, not blurrily enlarged into a bigger buffer.
    QImage source(32, 24, QImage::Format_ARGB32);
    source.fill(Qt::magenta);

    const QImage thumb = ImageUtils::generateThumbnail(source, QSize(200, 200));
    QVERIFY(!thumb.isNull());
    QCOMPARE(thumb.size(), QSize(32, 24));
}

void tst_ImageUtils::testGenerateThumbnailDoesNotUpscaleFromFile()
{
    const QString smallPath = m_tempDir.filePath("small_40x20.png");
    QImage small(40, 20, QImage::Format_ARGB32);
    small.fill(Qt::cyan);
    QVERIFY(small.save(smallPath));

    const QImage thumb = ImageUtils::generateThumbnail(smallPath, QSize(200, 200));
    QVERIFY(!thumb.isNull());
    QCOMPARE(thumb.size(), QSize(40, 20));
}

void tst_ImageUtils::testScaleImage()
{
    QImage source(100, 100, QImage::Format_ARGB32);
    source.fill(Qt::red);

    QImage scaled = ImageUtils::scaleImage(source, QSize(50, 50));
    QVERIFY(!scaled.isNull());
    QCOMPARE(scaled.width(), 50);
    QCOMPARE(scaled.height(), 50);
}

void tst_ImageUtils::testScaleImage_null()
{
    QImage scaled = ImageUtils::scaleImage(QImage(), QSize(50, 50));
    QVERIFY(scaled.isNull());
}

void tst_ImageUtils::testScaleImage_preservesAspectRatio()
{
    QImage source(200, 100, QImage::Format_ARGB32);
    source.fill(Qt::red);

    QImage scaled = ImageUtils::scaleImage(source, QSize(100, 100));
    QVERIFY(!scaled.isNull());
    QCOMPARE(scaled.width(), 100);
    QCOMPARE(scaled.height(), 50);
}

void tst_ImageUtils::testIsValidImage()
{
    QVERIFY(ImageUtils::isValidImage(m_testImagePath));
}

void tst_ImageUtils::testIsValidImage_invalidFile()
{
    QVERIFY(!ImageUtils::isValidImage(m_tempDir.filePath("not_image.txt")));
}

void tst_ImageUtils::testIsValidImage_nonExistent()
{
    QVERIFY(!ImageUtils::isValidImage("/nonexistent/path.png"));
}

void tst_ImageUtils::testGetImageSize()
{
    QSize size = ImageUtils::getImageSize(m_testImagePath);
    QCOMPARE(size, QSize(100, 100));

    QSize wideSize = ImageUtils::getImageSize(m_testImageWide);
    QCOMPARE(wideSize, QSize(200, 100));
}

void tst_ImageUtils::testGetImageSize_invalidFile()
{
    QSize size = ImageUtils::getImageSize("/nonexistent/path.png");
    QVERIFY(!size.isValid());
}

void tst_ImageUtils::testStripColorProfile_clearsTag()
{
    QImage img(16, 16, QImage::Format_ARGB32);
    img.fill(Qt::white);
    img.setColorSpace(QColorSpace(QColorSpace::SRgb));
    QVERIFY(img.colorSpace().isValid());

    ImageUtils::stripColorProfile(img);
    QVERIFY(!img.colorSpace().isValid());
}

void tst_ImageUtils::testStripColorProfile_nullImageIsNoop()
{
    QImage img;
    ImageUtils::stripColorProfile(img); // must not crash
    QVERIFY(img.isNull());
}

void tst_ImageUtils::testGenerateThumbnail_ignoreColorProfileStripsTag()
{
    QImage source(64, 64, QImage::Format_ARGB32);
    source.fill(Qt::green);
    source.setColorSpace(QColorSpace(QColorSpace::SRgb));

    const QImage stripped = ImageUtils::generateThumbnail(
        source, QSize(32, 32), Qt::SmoothTransformation, /*ignoreColorProfile=*/true);
    QVERIFY(!stripped.isNull());
    QVERIFY(!stripped.colorSpace().isValid());
}

void tst_ImageUtils::testGenerateThumbnail_keepsColorProfileByDefault()
{
    QImage source(64, 64, QImage::Format_ARGB32);
    source.fill(Qt::green);
    source.setColorSpace(QColorSpace(QColorSpace::SRgb));

    // QImage::scaled preserves the source colorSpace, so without the strip
    // request the thumbnail keeps the tag.
    const QImage tagged = ImageUtils::generateThumbnail(
        source, QSize(32, 32), Qt::SmoothTransformation, /*ignoreColorProfile=*/false);
    QVERIFY(!tagged.isNull());
    QVERIFY(tagged.colorSpace().isValid());
}

void tst_ImageUtils::imageInformationReadsExifAndHistogram()
{
    // JPEG APP1 / EXIF with an inline camera model and an out-of-line creation timestamp.
    QFile file(m_tempDir.filePath(QStringLiteral("camera.jpg")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    const QByteArray jpeg = QByteArray::fromHex(
        "ffd8ffe10042" "457869660000" "49492a0008000000"
        "0200" "100102000400000043616d00" "320102001400000026000000" "00000000"
        "323032343a30333a30342031323a33343a353600" "ffd9");
    QCOMPARE(file.write(jpeg), jpeg.size());
    file.close();

    QImage image(3, 1, QImage::Format_ARGB32);
    image.setPixelColor(0, 0, QColor(42, 64, 128));
    image.setPixelColor(1, 0, QColor(42, 64, 255));
    image.setPixelColor(2, 0, QColor(2, 3, 4, 0));
    const auto info = readImageInformation(file.fileName(), image);
    QCOMPARE(info.exifLines, QStringList{QStringLiteral("Cam")});
    QCOMPARE(info.creationTime.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")),
             QStringLiteral("2024-03-04 12:34:56"));
    QVERIFY(!info.creationTimeFromFile);
    QCOMPARE(info.histogram[0][42], quint64(2));
    QCOMPARE(info.histogram[1][64], quint64(2));
    QCOMPARE(info.histogram[2][128], quint64(1));
    QCOMPARE(info.histogram[2][255], quint64(1));
    QCOMPARE(info.histogram[0][2], quint64(0));
    QVERIFY(readImageInformation(m_testImagePath, image).exifLines.isEmpty());
}

void tst_ImageUtils::testNormalizeRotationDegrees()
{
    QCOMPARE(ImageUtils::normalizeRotationDegrees(0), 0);
    QCOMPARE(ImageUtils::normalizeRotationDegrees(90), 90);
    QCOMPARE(ImageUtils::normalizeRotationDegrees(180), 180);
    QCOMPARE(ImageUtils::normalizeRotationDegrees(270), 270);
    QCOMPARE(ImageUtils::normalizeRotationDegrees(360), 0);
    QCOMPARE(ImageUtils::normalizeRotationDegrees(450), 90);
    QCOMPARE(ImageUtils::normalizeRotationDegrees(-90), 270);
    QCOMPARE(ImageUtils::normalizeRotationDegrees(-180), 180);
    QCOMPARE(ImageUtils::normalizeRotationDegrees(-270), 90);
    QCOMPARE(ImageUtils::normalizeRotationDegrees(-360), 0);
}

void tst_ImageUtils::testRotateByRightAngle_cornersAndDimensions()
{
    QVERIFY(ImageUtils::rotateByRightAngle(QImage(), 90).isNull());

    // 4x2 asymmetric test image with distinct corner colors.
    QImage src(4, 2, QImage::Format_ARGB32);
    src.fill(Qt::black);
    const QColor topLeft(220, 20, 20);
    const QColor topRight(20, 220, 20);
    const QColor bottomLeft(20, 20, 220);
    const QColor bottomRight(220, 220, 20);
    src.setPixelColor(0, 0, topLeft);
    src.setPixelColor(3, 0, topRight);
    src.setPixelColor(0, 1, bottomLeft);
    src.setPixelColor(3, 1, bottomRight);

    const QImage rot0 = ImageUtils::rotateByRightAngle(src, 0);
    QCOMPARE(rot0.cacheKey(), src.cacheKey());
    QCOMPARE(rot0.size(), QSize(4, 2));

    const QImage rot360 = ImageUtils::rotateByRightAngle(src, 360);
    QCOMPARE(rot360.cacheKey(), src.cacheKey());

    // Clockwise 90° (rotate right): 4x2 -> 2x4.
    const QImage rot90 = ImageUtils::rotateByRightAngle(src, 90);
    QCOMPARE(rot90.size(), QSize(2, 4));
    QCOMPARE(rot90.pixelColor(0, 0), bottomLeft);
    QCOMPARE(rot90.pixelColor(1, 0), topLeft);
    QCOMPARE(rot90.pixelColor(0, 3), bottomRight);
    QCOMPARE(rot90.pixelColor(1, 3), topRight);

    // 180°: 4x2 -> 4x2.
    const QImage rot180 = ImageUtils::rotateByRightAngle(src, 180);
    QCOMPARE(rot180.size(), QSize(4, 2));
    QCOMPARE(rot180.pixelColor(0, 0), bottomRight);
    QCOMPARE(rot180.pixelColor(3, 0), bottomLeft);
    QCOMPARE(rot180.pixelColor(0, 1), topRight);
    QCOMPARE(rot180.pixelColor(3, 1), topLeft);

    // Counter-clockwise 90° (-90° / 270°, rotate left): 4x2 -> 2x4.
    const QImage rot270 = ImageUtils::rotateByRightAngle(src, -90);
    QCOMPARE(rot270.size(), QSize(2, 4));
    QCOMPARE(rot270.pixelColor(0, 0), topRight);
    QCOMPARE(rot270.pixelColor(1, 0), bottomRight);
    QCOMPARE(rot270.pixelColor(0, 3), topLeft);
    QCOMPARE(rot270.pixelColor(1, 3), bottomLeft);
    QCOMPARE(ImageUtils::rotateByRightAngle(src, 270), rot270);
}

void tst_ImageUtils::testRotateByRightAngle_preservesColorSpace()
{
    QImage tagged(8, 6, QImage::Format_ARGB32);
    tagged.fill(Qt::white);
    tagged.setColorSpace(QColorSpace(QColorSpace::DisplayP3));
    const QImage rotatedTagged = ImageUtils::rotateByRightAngle(tagged, 90);
    QCOMPARE(rotatedTagged.size(), QSize(6, 8));
    QCOMPARE(rotatedTagged.colorSpace(), tagged.colorSpace());

    QImage untagged(8, 6, QImage::Format_ARGB32);
    untagged.fill(Qt::white);
    ImageUtils::stripColorProfile(untagged);
    const QImage rotatedUntagged = ImageUtils::rotateByRightAngle(untagged, -90);
    QCOMPARE(rotatedUntagged.size(), QSize(6, 8));
    QVERIFY(!rotatedUntagged.colorSpace().isValid());
}

QTEST_MAIN(tst_ImageUtils)
#include "tst_ImageUtils.moc"
