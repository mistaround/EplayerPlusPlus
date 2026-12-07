#ifndef IMAGEINFORMATION_H
#define IMAGEINFORMATION_H

#include <QByteArray>
#include <QDateTime>
#include <QImage>
#include <QStringList>

#include <array>

struct ImageInformation
{
    QStringList exifLines;
    QDateTime creationTime;
    bool creationTimeFromFile = false;
    std::array<std::array<quint64, 256>, 3> histogram{};
};

ImageInformation readImageInformation(const QString &path, const QImage &image);
ImageInformation readImageInformationFromData(const QByteArray &rawBytes, const QImage &image);

#endif
