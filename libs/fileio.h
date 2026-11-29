#ifndef FILEIO_H
#define FILEIO_H

#include <QObject>
#include <QImageReader>
#include <QFile>
#include <QVariant>
#include <basedevice.h>
#include <baseclient.h>
#include <parameters.h>
#include <structuredefinitions.h>

//CFitsio Includes
#include "longnam.h"
#include "fitsio.h"

//KStars related includes
#include "stretch.h"
#include "math.h"
#include "dms.h"
#include "bayer.h"
#include <elementimg.h>


class fileio : public QObject
{
        Q_OBJECT
    public:

        /** Structure to hold FITS Header records */
        typedef struct
        {
            QString key;      /** FITS Header Key */
            QVariant value;   /** FITS Header Value */
            QString comment;  /** FITS Header Comment, if any */
        } Record;


        fileio();
        ~fileio();
        void deleteImageBuffer();
        bool logToSignal = false;
        // solveOptionsFromHeader controls getSolverOptionsFromFITS() -
        // plate-solving hints (RA/DEC/focal length/pixel size) read
        // from the header, irrelevant to a caller that only wants
        // stats/histogram/preview (e.g. stacker re-reading its own
        // synthetic FITS, which has no WCS cards at all and would
        // just log "cannot find X" every time for nothing). Defaults
        // to true, preserving every existing caller's behavior.
        bool loadImage(QString fileName, bool solveOptionsFromHeader = true);
        bool loadImageBufferOnly(QString fileName);
        bool loadFits(QString fileName, bool solveOptionsFromHeader = true);
        bool loadBlob(INDI::PropertyBlob pblob)
        {
            return loadBlob(pblob, 32);
        }
        bool loadBlob(INDI::PropertyBlob pblob, int histoSize)
        {
            return loadBlob(pblob, histoSize, 0);
        }
        // justLoadBuffer skips CalcStats()/generateQImage() the same
        // way loadImageBufferOnly() does for files - for callers that
        // only need the raw buffer/shape and would otherwise throw the
        // stats/histogram/preview away unused.
        bool loadBlob(INDI::PropertyBlob pblob, int histoSize, int i, bool justLoadBuffer = false);
        bool parseHeader();
        bool saveAsFITS(QString fileName, FITSImage::Statistic &imageStats, uint8_t *m_ImageBuffer, FITSImage::Solution solution,
                        QList<Record> &records, bool hasSolution);
        bool saveAsFITSSimple(QString fileName);

        bool loadOtherFormat(QString fileName);
        bool checkDebayer();
        bool debayer();
        bool debayer_8bit();
        bool debayer_16bit();
        bool getSolverOptionsFromFITS();

        // Issue #297 - checks whether the file already carries a full WCS
        // solution (CRVAL1/CRVAL2/CDELT2[/CROTA2] with an equatorial CTYPE)
        // instead of just the position/scale hints
        // getSolverOptionsFromFITS() above looks for - lets a caller skip
        // plate-solving entirely for a file that was already solved by a
        // previous session (inverts exactly what saveAsFITS() writes).
        // Opens/closes the file on its own, same as
        // getSolverOptionsFromFITS(); sets wcs_given/existingWCS on
        // success, leaves them untouched otherwise.
        bool getExistingWCS();

        // Set by checkDebayer() itself (needs the still-open fptr, so
        // loadFits() always calls it regardless of justLoadBuffer) -
        // lets a caller using loadImageBufferOnly()/loadFits() with
        // justLoadBuffer find out afterwards, once the file is
        // already closed, whether debayer() should be called (which
        // doesn't need fptr, so it's safe to call later).
        bool isBayered() const
        {
            return mIsBayered;
        }

        bool position_given = false;
        double ra;
        double dec;

        // Set by getExistingWCS() only - the file's own full WCS (center,
        // orientation, pixel scale, field size), not just the position
        // getSolverOptionsFromFITS() above extracts as a mere search hint.
        bool wcs_given = false;
        FITSImage::Solution existingWCS;

        bool scale_given = false;
        double scale_low;
        double scale_high;
        SSolver::ScaleUnits scale_units;

        bool imageBufferTaken = false;
        uint8_t *getImageBuffer();

        FITSImage::Statistic getStats()
        {
            return stats;
        }

        const QList<Record> &getRecords() const
        {
            return m_HeaderRecords;
        }

        void setRecords(QList<Record> &records)
        {
            m_HeaderRecords = records;
        }

        QImage getRawQImage()
        {
            return rawImage;
        }
        const QVector<uint32_t> &getCumulativeFrequency(uint8_t channel = 0) const
        {
            return m_CumulativeFrequency[channel];
        }
        const QVector<double> &getHistogramIntensity(uint8_t channel = 0) const
        {
            return m_HistogramIntensity[channel];
        }
        const QVector<double> &getHistogramFrequency(uint8_t channel = 0) const
        {
            return m_HistogramFrequency[channel];
        }
        OST::ImgData ImgStats();
        void generateQImage();

        // Preview-only - never affects what's read back from a saved
        // FITS, only the QImage/jpeg generateQImage() produces next.
        // Defaults to Auto, so every caller that never touches this
        // keeps today's exact behavior.
        void setStretchMode(StretchMode mode)
        {
            mStretchMode = mode;
        }

    private:
        QString file;
        fitsfile *fptr { nullptr };
        FITSImage::Statistic stats;
        QList<Record> m_HeaderRecords;
        /// Generic data image buffer
        uint8_t *m_ImageBuffer { nullptr };
        /// Above buffer size in bytes
        uint32_t m_ImageBufferSize { 0 };
        bool justLoadBuffer = false;
        StretchParams stretchParams;
        StretchMode mStretchMode = StretchMode::Auto;
        BayerParams debayerParams;
        bool mIsBayered = false;
        void logIssue(QString messsage);

        QImage rawImage;
        void CalcStats(int size);

        template <typename T>
        QPair<T, T> getParitionMinMax(uint32_t start, uint32_t stride);
        template <typename T>
        void calculateMinMax();
        template <typename T>
        void calculateMedian();
        template <typename T>
        void runningAverageStdDev();
        template <typename T>
        QPair<double, double> getSquaredSumAndMean(uint32_t start, uint32_t stride);
        template <typename T>
        void CalcHisto(int size);

        QVector<QVector<uint32_t>> m_CumulativeFrequency;
        QVector<QVector<double>> m_HistogramIntensity;
        QVector<QVector<double>> m_HistogramFrequency;
        QVector<double> m_HistogramBinWidth;
        uint16_t m_HistogramBinCount { 0 };
        double m_JMIndex { 1 };
        bool m_HistogramConstructed { false };


    signals:
        void logOutput(QString logText);

    private:
        void DummyFunctionToAvoidDefinedButNotUsedWarnings(void)
        {
            FITSImage::getColorChannelText(FITSImage::ColorChannel::RED);
            FITSImage::getShortParityText(FITSImage::Parity::BOTH);
            FITSImage::getParityText(FITSImage::Parity::BOTH);
            SSolver::getLogLevelString(SSolver::logging_level::LOG_ALL);
            SSolver::getMultiAlgoString(SSolver::MultiAlgo::MULTI_AUTO);
            SSolver::getCommandString(SSolver::ProcessType::EXTRACT, SSolver::EXTRACTOR_INTERNAL, SSolver::SOLVER_STELLARSOLVER);
            SSolver::getScaleUnitString(SSolver::ScaleUnits::ARCMIN_WIDTH);
            SSolver::getConvFilterString(SSolver::ConvFilterType::CONV_CUSTOM);
            SSolver::getShapeString(SSolver::SHAPE_CIRCLE);

        }
        void sendMessage(const QString &pMessage);

};

#endif // FILEIO_H
