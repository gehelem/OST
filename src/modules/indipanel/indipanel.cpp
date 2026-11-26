#include "indipanel.h"
#include "version.cc"

IndiPanel *initialize(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
{
    IndiPanel *basemodule = new IndiPanel(name, label, profile, availableModuleLibs);
    return basemodule;
}

IndiPanel::IndiPanel(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
    : IndiModule(name, label, profile, availableModuleLibs)
{
    setMetadata("thisGithash", QString::fromStdString(Version::GIT_SHA1));
    setMetadata("thisGitdate", QString::fromStdString(Version::GIT_DATE));
    setMetadata("thisGitmessage", QString::fromStdString(Version::GIT_COMMIT_SUBJECT));
    setMetadata("description", "Indi control panel");
    setMetadata("thisversion", QString::fromStdString(Version::GIT_TAG));
    setMetadata("template", "indipanel");

    // Own jpegquality setting, same shape as IndiModule::defineMeAsImager()'s
    // (indimodule.cpp) but hardcoded here rather than inherited from it -
    // this module isn't an imager (defineMeAsImager() would also pull in
    // exposure/gain/offset/bitdepth, meaningless for a generic device
    // panel), yet it saves JPEGs from any BLOB property it comes across
    // (onNewProperty()/onUpdateProperty()) and small/slow setups still need
    // a way to trade quality for less work there. Lower default than the
    // imager one (75 vs 100): those modules show one camera's own live
    // feed, this one can be saving several devices' BLOBs at once.
    giveMeAParms();
    if (!getStore()["parms"]->getElts()->contains("jpegquality"))
    {
        OST::ElementInt* i = new OST::ElementInt("jpegquality", "Jpeg quality", "exp050", "");
        i->setValue(75, false);
        i->setDirectEdit(true);
        i->setAutoUpdate(true);
        i->setMinMax(10, 100, false);
        i->setStep(10, false);
        i->setSlider(OST::SliderAndValue, false);
        getProperty("parms")->addElt(i);
    }

    connectIndi();
}

IndiPanel::~IndiPanel()
{

}

// Reproduces KStars' own INDI panel devcat ordering: Main Control,
// Connection, Options, then everything else in arrival order, General
// Info always last. render.js sorts level2 groups (and properties within
// one) by this string alone (buildLayout()) - without it every property
// shared the same hardcoded "00" order, an unstable tie with no real
// ranking at all. The trailing _orderSeq keeps that arrival-order
// guarantee for groups sharing the same rank (every "else" group, and
// properties within any single group).
QString IndiPanel::groupOrder(const QString &group)
{
    QString rank = "5";
    if (group == "Main Control") rank = "1";
    else if (group == "Connection") rank = "2";
    else if (group == "Options") rank = "3";
    else if (group == "General Info") rank = "9";
    return rank + QString("%1").arg(_orderSeq++, 5, 10, QChar('0'));
}
// A device has none of its properties yet at this point (they stream in
// right after, one newProperty() call each) - onNewProperty() alone
// already builds every property correctly (elements, group order, BLOB
// handling), so there is nothing left to do here.
void IndiPanel::onNewDevice(INDI::BaseDevice dp)
{
    Q_UNUSED(dp);
}
void IndiPanel::onRemoveDevice(INDI::BaseDevice dp)
{
    for(const QString &key : getStore().keys())
    {
        if (strcmp(dp.getDeviceName(), getProperty(key)->level1().toStdString().c_str()) == 0)
        {
            // Issue #294 - deferred, same reasoning as IndiModule::
            // removeProperty()'s own deleteOstProperty() calls: never run
            // ahead of an update already posted for this same property.
            invokeOnMainThread([this, key]() { deleteOstProperty(key); });
        }
    }
}
void IndiPanel::onNewProperty(INDI::Property pOrigProperty)
{
    //logDebug("IndiPanel::onNewProperty %1 %2", {pOrigProperty.getDeviceName(), pOrigProperty.getName()});

    // Issue #294 - the whole body runs on the main thread, not just
    // createProperty(): PropertyMulti/ElementBase are QObjects that take
    // their Qt thread affinity from whichever thread calls `new` on them,
    // and that affinity is what later decides whether eltEvent's emit
    // (from onUpdateProperty's own deferred write) is delivered directly
    // or queued onto - critically - the right thread. Built on the INDI
    // client's own socket thread (no Qt event loop there), the signal
    // would instead get queued towards a thread that never dequeues it,
    // silently dropping every update. This runs once per property, not
    // once per frame like onUpdateProperty's BLOB decode, so moving it
    // whole (including the BLOB case's one-time decode) is cheap.
    invokeOnMainThread([this, pOrigProperty]()
    {
        INDI::Property pProperty = pOrigProperty;
        QString dev = pProperty.getDeviceName();
        QString pro = pProperty.getName();
        QString devpro = dev + pro;
        QString mess;
    
        /* force group for blob types */
        QString group;
        if (pProperty.getType() != INDI_BLOB) group = pProperty.getGroupName();
        else group = pProperty.getLabel();
    
        OST::PropertyMulti* p = new OST::PropertyMulti(devpro, pProperty.getLabel(),
                OST::IntToPermission(pProperty.getPermission()),
                pProperty.getDeviceName(),
                group, groupOrder(group), false, false);
        p->setFreeValue(dev); // we keep original device name to avoid unwanted level1 device translations
        p->setState(OST::IntToState(pProperty.getState()), false);
    
        switch (pProperty.getType())
        {
    
            case INDI_NUMBER:
            {
                INDI::PropertyNumber n = pProperty;
    
                if ( (strcmp(pProperty.getName(), "CCD_EXPOSURE") == 0) ||
                        (strcmp(pProperty.getName(), "GUIDER_EXPOSURE") == 0) )
                {
                    INDI::BaseDevice wdp = getDevice(pProperty.getDeviceName());
                    if (wdp.getDriverInterface() & INDI::BaseDevice::CCD_INTERFACE)
                    {
                        setBLOBMode(B_ALSO, wdp.getDeviceName(), nullptr);
                    }
    
                }
                for (unsigned int i = 0; i < n.count(); i++)
                {
                    OST::ElementFloat* v = new OST::ElementFloat(n[i].getName(), n[i].label, QString::number(i), n[i].label);
                    v->setValue(n[i].getValue(), false);
                    //v->setMin(n[i].min, false); // commented as for example indi allows 0 with min=0.01 for CCD_EXPOSURE ... let's indi make controls
                    //v->setMax(n[i].max, false); // "  "   "   "
                    v->setStep(n[i].step, false);
                    v->setFormat(n[i].format, false);
                    p->addElt(v);
                }
                break;
            }
            case INDI_SWITCH:
            {
                INDI::PropertySwitch s = pProperty;
                for (unsigned int i = 0; i < s.count(); i++)
                {
                    OST::ElementBool* v = new OST::ElementBool(s[i].getName(), s[i].label, QString::number(i), s[i].label);
                    if (s[i].s == 0) v->setValue(false, false);
                    if (s[i].s == 1) v->setValue(true, true);
                    p->addElt(v);
                }
                p->setRule(OST::IntToRule(s.getRule()));
    
                break;
            }
            case INDI_TEXT:
            {
                INDI::PropertyText t = pProperty;
                for (unsigned int i = 0; i < t.count(); i++)
                {
                    OST::ElementString* v = new OST::ElementString(t[i].getName(), t[i].label, QString::number(i), t[i].label);
                    v->setValue(t[i].text, false);
                    p->addElt(v);
                }
                break;
            }
            case INDI_LIGHT:
            {
                INDI::PropertyLight l = pProperty;
                for (unsigned int i = 0; i < l.count(); i++)
                {
                    OST::ElementLight* v = new OST::ElementLight(l[i].getName(), l[i].label, QString::number(i), l[i].label);
                    v->setValue(OST::IntToState(l[i].getState()), true);
                    p->addElt(v);
                }
                break;
            }
            case INDI_BLOB:
            {
                INDI::PropertyBlob b = pProperty;
                setBLOBMode(B_ALSO, b.getDeviceName(), nullptr);
                for (unsigned int i = 0; i < b.count(); i++)
                {
                    OST::ElementImg* ei = new OST::ElementImg(b[i].getName(), b[i].label, QString::number(i), b[i].label);
                    _image = QSharedPointer<fileio>::create();
                    OST::ImgData dta;
                    if (_image->loadBlob(b, 64, i))
                    {
                        stats = _image->getStats();
                        QImage rawImage = _image->getRawQImage();
                        // Keyed by element name (CCD1/CCD2/...), not label - the
                        // label is free-form display text with no uniqueness
                        // guarantee, two chips on the same device can share one
                        // (a dual-sensor camera not modeled as a classic
                        // primary+guide head, where only the base class happens
                        // to hardcode distinct labels). The name is what the
                        // protocol itself guarantees unique per device.
                        atomicSaveJpeg(rawImage, getWebroot() + "/" + getModuleName() + QString(b.getDeviceName()) + b[i].getName() + ".jpeg",
                                       getInt("parms", "jpegquality"));
                        dta = _image->ImgStats();
                        dta.mUrlJpeg = getModuleName() + QString(b.getDeviceName()) + b[i].getName() + ".jpeg";
                        dta.mUrlFits = getModuleName() + QString(b.getDeviceName()) + b[i].getName() + ".FITS";
                    }
                    ei->setValue(dta, true);
                    p->addElt(ei);
                }
                break;
            }
            case INDI_UNKNOWN:
            {
                break;
            }
        }
        createProperty(p);
    });
}
void IndiPanel::onUpdateProperty (INDI::Property property)
{
    //    logDebug("IndiPanel::onUpdateProperty %1 %2", {property.getDeviceName(), property.getName()});

    QString dev = property.getDeviceName();
    QString pro = property.getName();
    QString devpro = dev + pro;

    // Issue #294 - decoding/disk I/O (the BLOB case below) stays on this
    // INDI client thread; only the actual write onto the shared
    // PropertyMulti/ElementBase objects is deferred to the main thread,
    // since that's what the main thread's own store-serializing code can
    // be reading from at the same time.
    QVariantMap values;
    QList<QPair<QString, OST::ImgData>> blobs;
    enum { None, Map, Blob } write = None;

    switch (property.getType())
    {
        case INDI_NUMBER:
        {
            INDI::PropertyNumber n = property;
            for (unsigned int i = 0; i < n.count(); i++) values[n[i].name] = n[i].value;
            write = Map;
            break;
        }
        case INDI_SWITCH:
        {
            INDI::PropertySwitch s = property;
            for (unsigned int i = 0; i < s.count(); i++) values[s[i].name] = (s[i].s != 0);
            write = Map;
            break;
        }
        case INDI_TEXT:
        {
            INDI::PropertyText t = property;
            for (unsigned int i = 0; i < t.count(); i++) values[t[i].name] = QString::fromUtf8(t[i].text);
            write = Map;
            break;
        }
        case INDI_LIGHT:
        {
            INDI::PropertyLight l = property;
            for (unsigned int i = 0; i < l.count(); i++) values[l[i].name] = l[i].getState();
            write = Map;
            break;
        }
        case INDI_BLOB:
        {
            INDI::PropertyBlob b = property;
            for (unsigned int i = 0; i < b.count(); i++)
            {
                _image = QSharedPointer<fileio>::create();
                OST::ImgData dta;

                if (_image->loadBlob(b, 64, i))
                {
                    stats = _image->getStats();
                    QImage rawImage = _image->getRawQImage();
                    // Same path as onNewProperty()'s own BLOB case - keyed
                    // by element name, not label, see its comment.
                    atomicSaveJpeg(rawImage, getWebroot() + "/" + getModuleName() + QString(b.getDeviceName()) + b[i].getName() + ".jpeg",
                                   getInt("parms", "jpegquality"));
                    dta = _image->ImgStats();
                    dta.mUrlJpeg = getModuleName() + QString(b.getDeviceName()) + b[i].getName() + ".jpeg";
                    dta.mUrlFits = getModuleName() + QString(b.getDeviceName()) + b[i].getName() + ".FITS";
                }
                blobs.append({ b[i].getName(), dta });
            }
            write = Blob;
            break;
        }
        case INDI_UNKNOWN:
        {
            break;
        }
    }

    OST::State newState = OST::IntToState(property.getState());
    invokeOnMainThread([this, devpro, values, blobs, write, newState]()
    {
        OST::PropertyMulti* p = getProperty(devpro);
        if (!p) return;
        if (write == Map) p->setAll(values);
        else if (write == Blob)
        {
            for (const auto &pr : blobs)
            {
                OST::ElementImg* ei = getEltImg(devpro, pr.first);
                if (ei) ei->setValue(pr.second, true);
            }
        }
        /* update state only if needed */
        if (p->state() != newState) p->setState(newState, true);
    });
}


void IndiPanel::onRemoveProperty(INDI::Property property)
{
    //    logDebug("IndiPanel::onRemoveProperty %1 %2", {property.getDeviceName(), property.getName()});

    QString dev = property.getDeviceName();
    QString pro = property.getName();
    QString devpro = dev + pro;
    //BOOST_LOG_TRIVIAL(debug) << "indi remove property " << devpro.toStdString();
    // Issue #294 - deferred, same reasoning as onRemoveDevice() above.
    invokeOnMainThread([this, devpro]() { deleteOstProperty(devpro); });
}

void IndiPanel::newMessage     (INDI::BaseDevice dp, int messageID)
{
    logInfo("%1 %2", {dp.getDeviceName(), QString::fromStdString(dp.messageQueue(messageID))});
}

void IndiPanel::onExternalEvent(OST::ExtEvent event)
{
    //qDebug() << "IndiPanel::onExternalEvent event = " << OST::ExtEvToString(event.ev) << " p=" << event.prpkey << " e=" <<
    //         event.eltkey << " l=" << event.lovkey << " i=" << event.line;

    /* don't process Indimodule specific events again */
    if (getStore().value(event.prpkey)->hasProfile()) return;
    //if (getStore().value(event.prpkey)->level1() == "Parameters") return;
    //if (getStore().value(event.prpkey)->level1() == "Module") return;

    QJsonObject o = event.data["m"].toObject()[this->getModuleName()].toObject();
    QJsonObject p = o["p"].toObject();
    QJsonObject e = p[event.prpkey].toObject()["e"].toObject();


    if (event.ev == OST::ExtEvType::SV)
    {
        QString realDevice = getStore().value(event.prpkey)->getFreeValue();
        QString realprop = event.prpkey;
        realprop.replace(realDevice, "");
        if (getStore().value(event.prpkey)->getElt(event.eltkey)->getType() == "bool")
        {
            bool b = e.begin().value().toBool();
            if ( b) sendModNewSwitch(realDevice, realprop, event.eltkey, ISS_ON);
            if (!b) sendModNewSwitch(realDevice, realprop, event.eltkey, ISS_OFF);
        }
    }

    if (event.ev == OST::ExtEvType::SA)
    {
        QJsonObject e = p[event.prpkey].toObject()["e"].toObject();
        QString eltkey = e.begin().key();
        QString realDevice = getStore().value(event.prpkey)->getFreeValue();
        QString realprop = event.prpkey;
        realprop.replace(realDevice, "");
        INDI::BaseDevice dp = getDevice(realDevice.toStdString().c_str());
        if (!dp.isValid())
        {
            logError("Unable to find %2 device. Aborting.", {realDevice});
            return;
        }

        /* bools */
        if (getStore().value(event.prpkey)->getElt(eltkey)->getType() == "bool")
        {
            INDI::PropertySwitch prop = dp.getSwitch(realprop.toStdString().c_str());
            if (!prop.isValid())
            {
                logError("Unable to find %2/%3 property. Aborting.", {realDevice, realprop});
                return;
            }

            for (std::size_t i = 0; i < prop.size(); i++)
            {
                QString name = QString::fromLocal8Bit(prop[i].getName());
                if (!e.contains(name)) continue;
                prop[i].setState(e.value(name).toBool() ? ISS_ON : ISS_OFF);
            }
            sendNewSwitch(prop);
            return;
        }

        /* Numbers */
        if (getStore().value(event.prpkey)->getElt(eltkey)->getType() == "int"
                || getStore().value(event.prpkey)->getElt(eltkey)->getType() == "float")
        {
            INDI::PropertyNumber prop = dp.getNumber(realprop.toStdString().c_str());
            if (!prop.isValid())
            {
                logError("Unable to find %2/%3 property. Aborting.", {realDevice, realprop});
                return;
            }

            for (std::size_t i = 0; i < prop.size(); i++)
            {
                prop[i].value = e.value(prop[i].name).toDouble();
                sendNewNumber(prop);
            }
            return;
        }

        /* texts */
        if (getStore().value(event.prpkey)->getElt(eltkey)->getType() == "string")
        {
            INDI::PropertyText prop = dp.getText(realprop.toStdString().c_str());
            if (!prop.isValid())
            {
                logError("Unable to find %2/%3 property. Aborting.", {realDevice, realprop});
                return;
            }

            for (std::size_t i = 0; i < prop.size(); i++)
            {
                prop[i].setText(e.value(prop[i].name).toString().toStdString());
                sendNewText(prop);
            }
            return;
        }
    }
}


