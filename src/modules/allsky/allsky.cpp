#include "allsky.h"
#include <QPainter>
#include <QStorageInfo>
#include <libnova/solar.h>
#include <libnova/julian_day.h>
#include <libnova/rise_set.h>
#include <libnova/transform.h>
#include <algorithm>
#include "version.cc"

Allsky *initialize(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
{
    Allsky *basemodule = new Allsky(name, label, profile, availableModuleLibs);
    return basemodule;
}

Allsky::Allsky(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
    : IndiModule(name, label, profile, availableModuleLibs)
{
    giveMeAnActions();

    loadOstPropertiesFromFile(":allsky.json");
    setMetadata("thisGithash", QString::fromStdString(Version::GIT_SHA1));
    setMetadata("thisGitdate", QString::fromStdString(Version::GIT_DATE));
    setMetadata("thisGitmessage", QString::fromStdString(Version::GIT_COMMIT_SUBJECT));
    setMetadata("description", "Allsky camera module");
    setMetadata("thisversion", QString::fromStdString(Version::GIT_TAG));
    setMetadata("template", "allsky");


    giveMeADevice("camera", "Camera", INDI::BaseDevice::CCD_INTERFACE);
    giveMeADevice("gps", "GPS", INDI::BaseDevice::GPS_INTERFACE);
    // "weather", matching the equipment rig vocabulary (EQUIPMENT_ROLES,
    // equipmentmodel.js) - this device's own INDI interface stays
    // GENERAL_INTERFACE (not every weather station declares
    // WEATHER_INTERFACE), only the role key changes.
    giveMeADevice("weather", "Météo", INDI::BaseDevice::GENERAL_INTERFACE);
    defineMeAsSequencer();


    if (getString("devices", "camera") != "") connectDevice(getString("devices", "camera"));
    if (getString("devices", "gps") != "") connectDevice(getString("devices", "gps"));
    if (getString("devices", "weather") != "") connectDevice(getString("devices", "weather"));


    OST::ElementBool* b = new OST::ElementBool("loop", "Play", "0", "");
    getProperty("actions")->addElt( b);
    b->setDirectEdit(true);
    b->setAutoUpdate(true);
    b = new OST::ElementBool("abort", "Stop", "2", "");
    getProperty("actions")->addElt( b);
    b->setDirectEdit(true);
    b->setAutoUpdate(true);
    b = new OST::ElementBool("pause", "Pause", "1", "");
    b->setDirectEdit(true);
    b->setAutoUpdate(true);
    getProperty("actions")->addElt(b);
    getProperty("actions")->deleteElt("startsequence");
    getProperty("actions")->deleteElt("abortsequence");
    getProperty("actions")->setElt("abort", true);
    getProperty("actions")->setRule(OST::SwitchsRule::OneOfMany);


    OST::ElementInt* i = new OST::ElementInt("delay", "Delay (s)", "0", "");
    i->setAutoUpdate(false);
    i->setDirectEdit(true);
    i->setValue(5);
    i->setSlider(OST::SliderAndValue, false);
    i->setMinMax(1, 120, false);
    i->setStep(1, false);
    getProperty("parms")->addElt( i);
    getEltFloat("parms", "exposure")->setAutoUpdate(false);

    mProcess = new QProcess(this);
    connect(mProcess, &QProcess::readyReadStandardOutput, this, &Allsky::processOutput);
    //connect(mProcess, &QProcess::readyReadStandardError, this, &Allsky::processError);
    connect(mProcess, &QProcess::errorOccurred, this, &Allsky::processError);
    connect(mProcess, static_cast<void(QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished), this,
            &Allsky::processFinished);

    mScheduleTimer.setInterval(5000); // every 5s check
    connect(&mScheduleTimer, &QTimer::timeout, this, &Allsky::OnScheduleTimer);
    mScheduleTimer.start();

    getProperty("gps")->disable();
    getProperty("geogps")->disable();

    // Was unconditional here, ignoring "startup" entirely - now decided by
    // IndiModule::onAfterInit() (indiatstart/devatstart/confsatstart),
    // called after the constructor finishes anyway (Controller::loadModule()/
    // ModuleWorker::start()).

    calculateSunset();

}

Allsky::~Allsky()
{
    //Q_CLEANUP_RESOURCE(dummy);
}

void Allsky::onAfterInit(void)
{
    IndiModule::onAfterInit();
    checkArchives();
};

void Allsky::onExternalEvent(OST::ExtEvent event)
{
    if (event.ev == OST::ExtEvType::SV && event.prpkey == "actions")
    {
        // onExternalEventBase already applied the incoming SV value - read
        // it before the forced setElt(..,true,..) below overwrites it to
        // true unconditionally, which used to make every branch run
        // regardless of whether this click actually turned the button on
        // (a toggle-off click, same key, false, re-ran the action too).
        if (!getBool(event.prpkey, event.eltkey)) return;
        getProperty(event.prpkey)->setElt(event.eltkey, true, true);
        if (event.eltkey == "pause")
        {
            enableParms(false);
            getProperty("actions")->setState(OST::Busy, true);
            setStateEvent(OST::Busy, "paused", "pause", "allsky capture paused");
            //startTimelapseBatch();
        }
        if (event.eltkey == "loop")
        {
            enableParms(false);
            getProperty("actions")->setState(OST::Busy, true);
            setStateEvent(OST::Busy, "looping", "loop", "allsky capture loop started");
            startLoop();
        }
        if (event.eltkey == "abort")
        {
            stopLoop();
        }
    }

    // Same class of bug as the "actions" block above - a toggle-off click
    // (same key, false) must not re-add the location.
    if (event.ev == OST::ExtEvType::SV && event.prpkey == "gps" && event.eltkey == "add"
            && getBool(event.prpkey, event.eltkey))
    {
        addGPSLocalization();
    }

    if (event.ev == OST::ExtEvType::SV && event.prpkey == "daily" && event.eltkey == "enable")
    {
        //bool b = e.data[keyprop].toMap()["elements"].toMap()[keyelt].toBool();
        //should i disable here other prog ?
    }

    if (event.ev == OST::ExtEvType::SV && event.prpkey == "parms" && event.eltkey == "exposure")
    {
        double f = event.data[event.eltkey].toDouble();
        int  d = getInt("parms", "delay");
        if ( f > d )
        {
            logWarning("Delay must be greater than exposure, increasing delay");
            int step = getEltInt("parms", "delay")->step();
            int dStepped = step * (int)(f / step) + step;
            getEltInt("parms", "delay")->setValue(dStepped, true);
        }
        getEltFloat("parms", "exposure")->setValue(f, true);
    }

    if (event.ev == OST::ExtEvType::SV && event.prpkey == "parms" && event.eltkey == "delay")
    {
        double d = event.data[event.eltkey].toInt();
        double  e = getFloat("parms", "exposure");
        if ( e > d )
        {
            logWarning("Delay must be greater than exposure, decreasing exposure value - 5%");
            getEltFloat("parms", "exposure")->setValue(d * 0.95, true);
        }
        getEltInt("parms", "delay")->setValue(d, true);
    }

    if (event.ev == OST::ExtEvType::GF && event.prpkey == "archives")
    {
        getProperty(event.prpkey)->fetchLine(event.line);
    }

    //    if (getModuleName() == e.module)
    //    {
    //        if (e.type == "afterinit")
    //        {
    //            checkArchives();
    //        }
    //        foreach(const QString &keyprop, e.data.keys())
    //        {
    //            if (e.type == "Flcreate" && keyprop == "geo")
    //            {
    //                getStore()[keyprop]->newLine(e.data[keyprop].toMap()["elements"].toMap());
    //            }
    //            if (e.type == "Fldelete" && keyprop == "geo")
    //            {
    //                double line = e.data[keyprop].toMap()["line"].toDouble();
    //                getStore()[keyprop]->deleteLine(line);
    //            }
    //            if (e.type == "Flupdate"  && keyprop == "geo")
    //            {
    //                double line = e.data[keyprop].toMap()["line"].toDouble();
    //                getStore()[keyprop]->updateLine(line, e.data[keyprop].toMap()["elements"].toMap());
    //            }
    //            if (e.type == "Flselect" && keyprop == "geo")
    //            {
    //                double line = e.data[keyprop].toMap()["line"].toDouble();
    //                QString id = getString("geo", "id", line);
    //                float lat = getFloat("geo", "lat", line);
    //                float lng = getFloat("geo", "long", line);
    //                getEltString("geo", "id")->setValue(id);
    //                getEltFloat("geo", "lat")->setValue(lat);
    //                getEltFloat("geo", "long")->setValue(lng);
    //            }
    //
    //        }
    //
    //    }
}
void Allsky::startLoop()
{
    if (mIsLooping)
    {
        logWarning("Already looping");
        return;
    }

    if (getBool("type", "manual")) logInfo("Start manual schedule");
    if (getBool("type", "fixed")) logInfo("Start fixed schedule");
    if (getBool("type", "sunset")) logInfo("Start sunset schedule");


    mIndex = 0;
    mKeog = QImage();
    mFolder = QDateTime::currentDateTime().toString("yyyyMMdd-hh-mm-ss");

    getProperty("log")->clearGrid();

    QDir dir0(getWebroot() + "/" + getModuleName() + "/" + mFolder + "/", {"*"});
    for(const QString &filename : dir0.entryList())
    {
        dir0.remove(filename);
    }

    QDir dir;
    dir.mkdir(getWebroot() + "/" + getModuleName());
    dir.mkdir(getWebroot() + "/" + getModuleName() + "/" + mFolder);
    dir.mkdir(getWebroot() + "/" + getModuleName() + "/" + mFolder + "/images");
    connectIndi();
    connectDevice(getString("devices", "camera"));
    setBLOBMode(B_ALSO, getString("devices", "camera").toStdString().c_str(), nullptr);
    enableDirectBlobAccess(getString("devices", "camera").toStdString().c_str(), nullptr);

    if (!setFocalLengthAndDiameter())
    {
        getProperty("actions")->setState(OST::Error, true);
        mIsLooping = false;
        enableParms(true);
        getProperty("actions")->setElt("abort", true, true);
        return;
    }

    if (!requestCapture(getString("devices", "camera"), getFloat("parms", "exposure"), getInt("parms", "gain"), getInt("parms",
                        "offset")))
    {
        getProperty("actions")->setState(OST::Error, true);
        mIsLooping = false;
        enableParms(true);
        getProperty("actions")->setElt("abort", true, true);
        return;
    }

    mTimer.setInterval(getInt("parms", "delay") * 1000);
    connect(&mTimer, &QTimer::timeout, this, &Allsky::OnTimer);
    mTimer.start();
    getProperty("actions")->setState(OST::Busy, true);
    mIsLooping = true;

}
void Allsky::stopLoop()
{
    if (!mIsLooping) return;

    if (getBool("type", "manual")) logInfo("Stop manual schedule");
    if (getBool("type", "fixed")) logInfo("Stop fixed schedule");
    if (getBool("type", "sunset")) logInfo("Stop sunset schedule");

    mTimer.stop();
    disconnect(&mTimer, &QTimer::timeout, this, &Allsky::OnTimer);

    mIsLooping = false;
    mFirstStack = true;

    // A previous timelapse render left running (startTimelapseBatch()
    // below would otherwise just skip starting a new one and leave this
    // one as an orphaned subprocess if the module gets torn down first).
    if (mProcess->state() != QProcess::NotRunning)
    {
        logWarning("Stopping loop while a previous timelapse render is still in progress - killing it");
        mProcess->kill();
        mProcess->waitForFinished(3000);
    }

    startTimelapseBatch();
    enableParms(true);
    getProperty("actions")->setElt("abort", true, true);
    getProperty("actions")->setState(OST::Ok, true);
    setStateEvent(OST::Ok, "idle", "abort", "allsky capture aborted");
}
void Allsky::startTimelapseBatch()
{
    logInfo("Generating timelapse");
    if (mProcess->state() != 0)
    {
        qDebug() << "can't start process";
    }
    else
    {
        QString program = "ffmpeg";
        QStringList arguments;
        arguments << "-framerate" << "30";
        arguments << "-pattern_type" << "glob";
        arguments << "-i" << getWebroot() + "/" + getModuleName() + "/" + mFolder +  "/images/*.jpeg";
        arguments << "-c:v" << "libx264";
        arguments << "-pix_fmt" << "yuv420p";
        arguments << "-framerate" << "30";
        arguments << "-y";
        arguments << getWebroot() + "/" + getModuleName() + "/" + mFolder + "/timelapse.mp4";
        qDebug() << "PROCESS ARGS " << arguments;
        mProcess->start(program, arguments);

    }

}
void Allsky::processFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    Q_UNUSED(exitStatus);
    OST::VideoData v;
    v.url = getModuleName() + "/" + mFolder + "/timelapse.mp4";
    getEltVideo("timelapse", "video1")->setValue(v, true);
    logInfo("Timelapse ready (%1)", {QString::number(exitCode)});
    if (!mIsLooping) moveCurrentToArchives();
}
void Allsky::processOutput()
{
    QString output = mProcess->readAllStandardOutput();
    logDebug("Process output log : %1", {output});
}
void Allsky::processError(QProcess::ProcessError error)
{
    //QString output = mProcess->readAllStandardError();
    logWarning("Process error log : %1", {static_cast<int>(error)});
    logWarning("Timelapse failed");
    if (!mIsLooping) moveCurrentToArchives();

}
void Allsky::newBLOB(INDI::PropertyBlob pblob)
{
    // Issue #294 - mIsLooping is also written from startLoop()/stopLoop()/
    // OnScheduleTimer() (main thread); read it as one step via
    // invokeOnMainThreadBlocking instead of reading it directly from this
    // (INDI) thread, same pattern as every other module's own newBLOB()
    // guard. The heavy decode/stacking/overlay work below still runs on
    // this thread.
    bool looping = invokeOnMainThreadBlocking<bool>([this]()
    {
        return mIsLooping;
    });

    if
    (
        (QString(pblob.getDeviceName()) == getString("devices", "camera")) && looping
    )
    {
        QStorageInfo storage(getWebroot());
        qint64 freeBytes  = storage.bytesFree();
        qint64 totalBytes = storage.bytesTotal();
        if (totalBytes > 0 && freeBytes * 100 / totalBytes < getMinFreePercent())
        {
            logWarning("Allsky: disk too full (%1 MB free, threshold %2%) — frame not saved",
            {freeBytes / (1024 * 1024), getMinFreePercent()});
            return;
        }

        // Issue #294 - fire-and-forget: this write doesn't gate anything
        // below, deferred onto the main thread like every other direct
        // model write reachable from this (INDI) thread.
        invokeOnMainThread([this]() { getProperty("actions")->setState(OST::Ok, true); });

        // Everything below reads _image (directly, or via the "mStats"
        // snapshot taken right after loading) - all of it runs inside
        // this one afterLoad callback, still holding mImageMutex, so a
        // concurrent "imgparms.stretch" edit can't mutate _image mid-frame.
        loadImageFromBlob(pblob, 64, [this, &pblob]()
        {
            QList<fileio::Record> rec = _image->getRecords();
            mStats = _image->getStats();
            _image->saveAsFITS(getWebroot() + "/" + getModuleName() + QString(pblob.getDeviceName()) + ".FITS", mStats,
                               _image->getImageBuffer(),
                               FITSImage::Solution(), rec, false);

            mIndex++;
            QImage rawImage = _image->getRawQImage();
            QImage im = rawImage.convertToFormat(QImage::Format_RGB32);
            im.setColorTable(rawImage.colorTable());
            QRect r;
            r.setRect(rawImage.width() / 2, 1, 1, rawImage.height());
            // Frame size changed: restart the stack to avoid out of bounds access
            if (!mFirstStack && mImageStacked.size() != im.size())
            {
                logWarning("Frame size changed (%1x%2 -> %3x%4), restarting star trail stack",
                           {mImageStacked.width(), mImageStacked.height(), im.width(), im.height()});
                mFirstStack = true;
            }
            if (mFirstStack)
            {
                mImageStacked = im;
                mFirstStack = false;
            }
            else
            {
                for (int y = 0; y < im.height(); ++y)
                {
                    QRgb *line_current = reinterpret_cast<QRgb*>(im.scanLine(y));
                    QRgb *line_stacked = reinterpret_cast<QRgb*>(mImageStacked.scanLine(y));
                    for (int x = 0; x < im.width(); ++x)
                    {
                        QRgb &rgb_current = line_current[x];
                        QRgb &rgb_stacked = line_stacked[x];
                        rgb_stacked = qRgb(
                                          std::max(qRed(rgb_current), qRed(rgb_stacked)),
                                          std::max(qGreen(rgb_current), qGreen(rgb_stacked)),
                                          std::max(qBlue(rgb_current), qBlue(rgb_stacked))
                                      );
                    }
                }
            }
            atomicSaveJpeg(mImageStacked, getWebroot() + "/" + getModuleName() + "/" + mFolder + "/stacked.jpeg");


            QImage image1 = mKeog;
            QImage image2 = im.copy(r);

            // Draw weather data overlay on the 1px band
            QPainter bandPainter(&image2);

            // Temperature: red point (range -15°C to +35°C)
            float tempKeog = getFloat("measures", "temp");
            // Always draw temperature (0°C is a valid value)
            float tempMin = -15.0;
            float tempMax = 35.0;
            float tempNormalized = (tempKeog - tempMin) / (tempMax - tempMin); // 0 to 1
            int tempY = image2.height() - (int)(tempNormalized * image2.height()); // Invert Y (0=top)

            // Clamp to image bounds
            if (tempY < 0) tempY = 0;
            if (tempY >= image2.height()) tempY = image2.height() - 1;

            bandPainter.setPen(QPen(QColor(255, 0, 0), 1)); // Red
            bandPainter.drawPoint(0, tempY);

            // Humidity: green point (range 0% to 100%)
            float humKeog = getFloat("measures", "hum");
            if (humKeog != 0)
            {
                float humNormalized = humKeog / 100.0; // 0 to 1
                int humY = image2.height() - (int)(humNormalized * image2.height());

                if (humY < 0) humY = 0;
                if (humY >= image2.height()) humY = image2.height() - 1;

                bandPainter.setPen(QPen(QColor(0, 255, 0), 1)); // Green
                bandPainter.drawPoint(0, humY);
            }

            // Pressure: blue point (range 950 to 1050 hPa)
            float pressKeog = getFloat("measures", "press");
            if (pressKeog != 0)
            {
                float pressMin = 950.0;
                float pressMax = 1050.0;
                float pressNormalized = (pressKeog - pressMin) / (pressMax - pressMin);
                int pressY = image2.height() - (int)(pressNormalized * image2.height());

                if (pressY < 0) pressY = 0;
                if (pressY >= image2.height()) pressY = image2.height() - 1;

                bandPainter.setPen(QPen(QColor(0, 0, 255), 1)); // Blue
                bandPainter.drawPoint(0, pressY);
            }

            bandPainter.end();

            QImage result(mKeog.width() + 1, rawImage.height(), QImage::Format_RGB32);
            QPainter painter(&result);
            painter.drawImage(0, 0, image1);
            painter.drawImage(mKeog.width(), 0, image2);
            mKeog = result;

            atomicSaveJpeg(mKeog, getWebroot() + "/" + getModuleName() + "/" + mFolder + "/keogram.jpeg");
            OST::ImgData keo;
            keo.mUrlJpeg = getModuleName() + "/" + mFolder + "/keogram" + ".jpeg";

            r.setRect(0, 0, im.width(), im.height() / 10);
            QPainter p;
            p.begin(&im);
            p.setPen(QPen(Qt::red));
            p.setFont(QFont("Times", 15, QFont::Bold));
            p.drawText(r, Qt::AlignLeft, QDateTime::currentDateTime().toString("dd/MM/yyyy hh:mm:ss zzz") );

            // Display weather data below date/time with color-coded text (vertical layout)
            float temp = getFloat("measures", "temp");
            float hum = getFloat("measures", "hum");
            float press = getFloat("measures", "press");

            int lineHeight = 18; // Reduced line height for tighter spacing
            int yStart = im.height() / 10; // Start position below date/time
            int xPos = 5; // Left margin

            p.setFont(QFont("Times", 12, QFont::Bold)); // Slightly smaller font

            // Temperature in red (always displayed)
            p.setPen(QPen(QColor(255, 0, 0))); // Red
            QString tempText = QString("T: %1°C").arg(temp, 0, 'f', 1);
            p.drawText(xPos, yStart, tempText);

            // Humidity in green
            if (hum != 0)
            {
                p.setPen(QPen(QColor(0, 255, 0))); // Green
                QString humText = QString("H: %1%").arg(hum, 0, 'f', 0);
                p.drawText(xPos, yStart + lineHeight, humText);
            }

            // Pressure in blue
            if (press != 0)
            {
                p.setPen(QPen(QColor(0, 0, 255))); // Blue
                QString pressText = QString("P: %1 hPa").arg(press, 0, 'f', 0);
                p.drawText(xPos, yStart + 2 * lineHeight, pressText);
            }

            p.end();

            int quality = getInt("imgparms", "jpegquality");
            atomicSaveJpeg(im, getWebroot() + "/" + getModuleName() + QString(pblob.getDeviceName()) + ".jpeg", quality);
            OST::ImgData dta = _image->ImgStats();
            dta.mUrlJpeg = getModuleName() + QString(pblob.getDeviceName()) + ".jpeg";
            dta.mAlternates.clear();
            dta.mAlternates.push_front(getModuleName() + "/" + mFolder + "/keogram" + ".jpeg");
            dta.mAlternates.push_front(getModuleName() + "/" + mFolder + "/stacked" + ".jpeg");

            QString _n = QStringLiteral("%1").arg(mIndex, 10, 10, QLatin1Char('0'));
            im.save(getWebroot() + "/" + getModuleName() + "/" + mFolder + + "/images/" + _n + ".jpeg", "JPG", 100);

            QDateTime logTime = QDateTime::currentDateTime();
            double snr = mStats.SNR;
            bool autoEnabled = getBool("autoparms", "enabled");
            QString autoMeasure = getString("autoparms", "measure");
            double meanVal = mStats.mean[0];
            double medianVal = mStats.median[0];

            // Issue #294 - batch every remaining OST model write (keogram/
            // image/log, plus the auto-exposure-or-gain adjustment, itself
            // a model write) into one step deferred onto the main thread;
            // everything above is pure image decode/compute/disk I/O and
            // stays on this (INDI) thread.
            invokeOnMainThread([this, keo, dta, logTime, snr, autoEnabled, autoMeasure, meanVal, medianVal]()
            {
                getEltImg("keogram", "image1")->setValue(keo, true);
                getEltImg("image", "image")->setValue(dta, true);

                getEltDateTime("log", "time")->setValue(logTime, false);
                getEltFloat("log", "snr")->setValue(snr, true);
                getProperty("log")->push();

                if (autoEnabled)
                {
                    if (autoMeasure == "mean") computeExposureOrGain(meanVal);
                    if (autoMeasure == "median") computeExposureOrGain(medianVal);
                }
            });
        });
    }


}
void Allsky::updateProperty(INDI::Property property)
{
    // Chain up: IndiModule::updateProperty() refreshes devices.*'s own LOV
    // on a CONNECTION change (issue #231) - overriding this method
    // entirely, as this one does, otherwise silently skips that.
    IndiModule::updateProperty(property);

    if (strcmp(property.getName(), "CCD1") == 0)
    {
        newBLOB(property);
    }
    if (
        (property.getDeviceName() == getString("devices", "gps"))
        &&  (!getProperty("gps")->isEnabled())
    )
    {
        // Issue #294 - defer the model write onto the main thread.
        invokeOnMainThread([this]()
        {
            getProperty("gps")->enable();
            getProperty("geogps")->enable();
        });
    }

    if (
        (property.getDeviceName() == getString("devices", "gps"))
        &&  (property.getName()   == std::string("GEOGRAPHIC_COORD"))
        &&  (property.getState() == IPS_OK)
    )
    {
        INDI::PropertyNumber n = property;
        double lat = n[0].value, lon = n[1].value, elev = n[2].value;
        // Issue #294 - defer the model write onto the main thread.
        invokeOnMainThread([this, lat, lon, elev]()
        {
            getEltFloat("geogps", "lat")->setValue(lat, true);
            getEltFloat("geogps", "long")->setValue(lon, true);
            getEltFloat("geogps", "elev")->setValue(elev, true);
        });
    }
    if (
        (property.getDeviceName() == getString("devices", "weather"))
        &&  (property.getName()   == std::string("WEATHER_PARAMETERS"))
    )
    {
        INDI::PropertyNumber n = property;
        QDateTime now = QDateTime::currentDateTime();
        QList<QPair<QString, double>> readings;
        for (size_t i = 0; i < n.size(); i++)
        {
            if (n[i].getName() == std::string("WEATHER_TEMPERATURE"))
                readings.append({"temp", n[i].value});
            if (n[i].getName() == std::string("WEATHER_HUMIDITY"))
                readings.append({"hum", n[i].value});
            if (n[i].getName() == std::string("WEATHER_PRESSURE"))
                readings.append({"press", n[i].value});
        }
        // Issue #294 - defer the model writes onto the main thread.
        invokeOnMainThread([this, now, readings]()
        {
            getEltDateTime("history", "D")->setValue(now, true);
            for (const auto &reading : readings)
            {
                if (reading.first == "temp")
                    getEltFloat("measures", "temp")->setValue(reading.second, true);
                if (reading.first == "hum")
                    getEltFloat("measures", "hum")->setValue(reading.second, true);
                if (reading.first == "press")
                    getEltFloat("measures", "press")->setValue(reading.second, true);
                getEltString("history", "S")->setValue(reading.first, false);
                getEltFloat("history", "Y")->setValue(reading.second, false);
                getProperty("history")->push();
            }
        });
    }
    if (
        (property.getDeviceName() == getString("devices", "gps"))
        &&  (property.getName()   == std::string("TIME_UTC"))
        &&  (property.getState() == IPS_OK)
    )
    {
        INDI::PropertyText t = property;
        QString time_format = "yyyy-MM-ddTHH:mm:ss";
        QString s = t[0].text;
        QDateTime d = QDateTime::fromString(s, time_format);
        QString offset = t[1].text;
        // Issue #294 - defer the model write onto the main thread.
        invokeOnMainThread([this, d, offset]()
        {
            getEltDate("geogps", "date")->setValue(d.date(), false);
            getEltTime("geogps", "time")->setValue(d.time(), false);
            getEltString("geogps", "offset")->setValue(offset, true);
        });
    }

}

void Allsky::OnTimer()
{
    if (getBool("actions", "abort") || getBool("actions", "pause")) return;
    if (!requestCapture(getString("devices", "camera"), getFloat("parms", "exposure"), getInt("parms", "gain"), getInt("parms",
                        "offset")))
    {
        getProperty("actions")->setState(OST::Error, true);
    }
    else
    {
        getProperty("actions")->setState(OST::Busy, true);
    }

}
void Allsky::OnScheduleTimer()
{
    calculateSunset();

    if (getBool("actions", "abort") || getBool("actions", "pause")) return;

    QTime now = QDateTime::currentDateTime().time();

    if (getBool("type", "sunset"))
    {
        QTime start = getTime("coming", "sunset"); // coucher
        QTime stop = getTime("coming", "sunrise"); // lever
        if (start < stop) // daytime requested
        {
            logError("sunrise > sunset ???");
        }
        if (start > stop) // nighttime requested
        {
            if (((now > start ) || (now < stop)) && (!mIsLooping))
            {
                logInfo("Start sunset schedule");
                startLoop();
            }
            if (((now < start ) && (now > stop)) && (mIsLooping))
            {
                logInfo("Stop sunset schedule");
                stopLoop();
            }
        }
        return;
    }

    if (getBool("type", "fixed"))
    {
        QTime start = getTime("daily", "begin");
        QTime stop = getTime("daily", "end");
        if (start == stop)
        {
            logError("Can't do anything when start time equals stop time, daily schedule disabled.");
            //getEltBool("daily", "enable")->setValue(false, true);
            return;
        }
        if (start < stop) // daytime requested
        {
            if ((now > start ) && (now < stop) && (!mIsLooping))
            {
                logInfo("Start daily schedule");
                startLoop();
            }
            if (((now < start ) || (now > stop)) && (mIsLooping))
            {
                logInfo("Stop daily schedule");
                stopLoop();
            }
        }
        if (start > stop) // nighttime requested
        {
            if (((now > start ) || (now < stop)) && (!mIsLooping))
            {
                logInfo("Start nightly schedule");
                startLoop();
            }
            if (((now < start ) && (now > stop)) && (mIsLooping))
            {
                logInfo("Stop nightly schedule");
                stopLoop();
            }
        }
        return;
    }

    if (getBool("type", "manual") && !mIsLooping)
    {
        startLoop();

    }
    if (!getBool("type", "manual") && mIsLooping)
    {
        stopLoop();
    }


}
void Allsky::computeExposureOrGain(double fromValue)
{
    QString elt = "";
    if (getString("autoparms", "expgain") == "exp") elt = "exposure";
    if (getString("autoparms", "expgain") == "gain") elt = "gain";
    double target = getFloat("autoparms", "target");
    double threshold = getFloat("autoparms", "threshold") / 100; // not used ATM, we'll see that later
    double coef = target / fromValue;
    double val = 0;
    if (elt == "exposure") val = getFloat("parms", elt);
    if (elt == "gain") val = getInt("parms", elt);

    int    delay = getInt("parms", "delay");
    double newval = val * coef;
    if (elt == "exposure" && newval > delay)
    {
        newval = 0.95 * delay;
    }
    if (newval < getFloat("autoparms", "min"))
    {
        newval = getFloat("autoparms", "min");
    }
    if (newval > getFloat("autoparms", "max"))
    {
        newval = getFloat("autoparms", "max");
    }
    if (elt == "exposure") getEltFloat("parms", elt)->setValue(newval, true);
    if (elt == "gain") getEltInt("parms", elt)->setValue(newval, true);



}
void Allsky::checkArchives(void)
{
    getProperty("archives")->clearGrid();
    QStringList folders;

    //check existing folders
    QDirIterator itFolders(getWebroot() + "/" + getModuleName() + "/archives", QDirIterator::Subdirectories);
    while (itFolders.hasNext())
    {
        QString d = itFolders.next();
        d.replace(getWebroot() + "/" + getModuleName() + "/archives", "");
        if (d.endsWith("/.") && !d.contains("images") && d != "/.")
        {
            QString dd = d;
            dd.replace("/.", "");
            if (!folders.contains(dd))
            {
                folders.append(dd);
            }
        }
    }

    folders.sort();
    for (const auto &f : folders)
    {
        QString dd = f;
        OST::ImgData i = getEltImg("archives", "keogram")->value();
        i.mUrlJpeg = getModuleName() + "/archives" + dd + "/keogram.jpeg";
        getEltImg("archives", "keogram")->setValue(i);
        i = getEltImg("archives", "stack")->value();
        i.mUrlJpeg = getModuleName() + "/archives" + dd + "/stacked.jpeg";
        getEltImg("archives", "stack")->setValue(i);
        OST::VideoData v = getEltVideo("archives", "timelapse")->value();
        v.url = getModuleName() + "/archives" + dd + "/timelapse.mp4";
        getEltVideo("archives", "timelapse")->setValue(v);
        getEltString("archives", "date")->setValue(dd.replace("/", ""));
        getProperty("archives")->push();
    }
}
void Allsky::moveCurrentToArchives(void)
{
    QDir dir;
    dir.mkdir(getWebroot() + "/" + getModuleName() + "/archives");
    dir.rename(getWebroot() + "/" + getModuleName() + "/" + mFolder,
               getWebroot() + "/" + getModuleName() + "/archives/" + mFolder);
    if (!getBool("keepimages", "enable"))
    {
        QDir dd(getWebroot() + "/" + getModuleName() + "/archives/" + mFolder + "/images");
        dd.removeRecursively();
    }

    checkArchives();
}
void Allsky::calculateSunset(void)
{
    double JD = ln_get_julian_from_sys();

    ln_rst_time rst;
    ln_zonedate rise, set, transit;
    ln_lnlat_posn observer;
    observer.lat = getFloat("geo", "lat");
    observer.lng = getFloat("geo", "long");
    if (ln_get_solar_rst(JD, &observer, &rst) != 0)
    {
        logError("Sun is circumpolar");
        return;
    }
    else
    {
        ln_get_local_date(rst.rise, &rise);
        ln_get_local_date(rst.transit, &transit);
        ln_get_local_date(rst.set, &set);
        QTime t;
        t.setHMS(rise.hours, rise.minutes, rise.seconds);
        getEltTime("coming", "sunrise")->setValue(t, false);
        t.setHMS(set.hours, set.minutes, set.seconds);
        getEltTime("coming", "sunset")->setValue(t, true);
    }

}
void Allsky::addGPSLocalization(void)
{
    getEltFloat("geo", "lat")->setValue(getFloat("geogps", "lat"), false);
    getEltFloat("geo", "long")->setValue(getFloat("geogps", "long"), false);
    getEltString("geo", "id")->setValue("GPS", false);
    getProperty("geo")->push();
}
void Allsky::enableParms(bool enable)
{
    if (enable)
    {
        getProperty("daily")->enable();
        getProperty("type")->enable();
    }
    else
    {
        getProperty("daily")->disable();
        getProperty("type")->disable();
    }
}
