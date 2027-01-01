#include <QImage>
#include <QString>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include "app/core/film_frame_writer.h"

namespace {

using App::Core::FilmFrameWriter;

TEST(FilmFrameWriter, SavesEveryFrameWhenTheSourceIsReused) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const auto path = [&](int frame) {
    return directory.filePath(QStringLiteral("%1.png").arg(frame));
  };
  FilmFrameWriter writer;
  QImage image(513, 319, QImage::Format_ARGB32);
  constexpr int k_frames = 23;
  for (int i = 0; i < k_frames; ++i) {
    image.fill(qRgba(107, 9 + i, 212, 147));
    writer.enqueue(path(i), image);
  }
  ASSERT_TRUE(writer.finish());
  for (int i = 0; i < k_frames; ++i) {
    const QImage saved(path(i));
    ASSERT_EQ(saved.size(), image.size()) << i;
    EXPECT_EQ(saved.pixel(512, 318), qRgba(107, 9 + i, 212, 147)) << i;
  }
}

TEST(FilmFrameWriter, ReportsAnUnwritableFinalFrame) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  FilmFrameWriter writer;
  QImage image(117, 83, QImage::Format_RGB32);
  image.fill(Qt::red);
  const QString path = directory.filePath(QStringLiteral("ok.png"));
  writer.enqueue(path, image);
  writer.enqueue(directory.filePath(QStringLiteral("missing/last.png")), image);
  EXPECT_FALSE(writer.finish());
  EXPECT_TRUE(writer.failed());
  EXPECT_EQ(QImage(path), image);
}

TEST(FilmFrameWriter, FinishesOutstandingWorkOnEarlyTeardown) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const QString path = directory.filePath(QStringLiteral("final.png"));
  QImage image(177, 153, QImage::Format_RGB32);
  image.fill(Qt::green);
  {
    FilmFrameWriter writer;
    writer.enqueue(path, image);
  }
  EXPECT_EQ(QImage(path), image);
}

} // namespace
