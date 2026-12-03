#include "elementfactory.h"
namespace  OST
{

ElementBase *ElementFactory::createElement(const QString &key, const QVariantMap &pData)
{
    //qDebug() << "ElementFactory::createElement " << "-" << pData;
    if (pData.contains("type"))
    {
        if (pData["type"].toString() == "bool")
        {
            auto *pElement = new ElementBool(key,
                                             pData["label"].toString(),
                                             pData["order"].toString(),
                                             pData["hint"].toString()
                                            );
            pElement->setValue(pData["value"].toBool(), false);
            if (pData.contains("autoupdate")) pElement->setAutoUpdate(pData["autoupdate"].toBool());
            if (pData.contains("directedit")) pElement->setDirectEdit(pData["directedit"].toBool());
            if (pData.contains("badge")) pElement->setBadge(pData["badge"].toBool());
            return pElement;
        }
        if (pData["type"].toString() == "light")
        {
            auto *pElement = new ElementLight(key,
                                              pData["label"].toString(),
                                              pData["order"].toString(),
                                              pData["hint"].toString()
                                             );
            if (pData.contains("value")) pElement->setValue(IntToState(pData["value"].toInt()), false);
            if (pData.contains("autoupdate")) pElement->setAutoUpdate(pData["autoupdate"].toBool());
            if (pData.contains("directedit")) pElement->setDirectEdit(pData["directedit"].toBool());
            if (pData.contains("preicon")) pElement->setPreIcon(pData["preicon"].toString());
            if (pData.contains("posticon")) pElement->setPostIcon(pData["posticon"].toString());
            return pElement;
        }
        if (pData["type"].toString() == "string")
        {
            auto *pElement = new ElementString(key,
                                               pData["label"].toString(),
                                               pData["order"].toString(),
                                               pData["hint"].toString()
                                              );
            pElement->setValue(pData["value"].toString(), false);
            if (pData.contains("autoupdate")) pElement->setAutoUpdate(pData["autoupdate"].toBool());
            if (pData.contains("directedit")) pElement->setDirectEdit(pData["directedit"].toBool());
            if (pData.contains("preicon")) pElement->setPreIcon(pData["preicon"].toString());
            if (pData.contains("posticon")) pElement->setPostIcon(pData["posticon"].toString());
            if (pData.contains("listOfValues"))
            {
                if (pData["listOfValues"].typeId() == QMetaType::QVariantList)
                {
                    QList ll  = pData["listOfValues"].toList();
                    foreach (auto line, ll)
                    {
                        pElement->lovAdd(line.toList()[0].toString(), line.toList()[1].toString());
                    }
                }
                else
                {
                    LovScope scope = LovScope::Module;
                    if (pData.contains("listOfValuesIsExternal") && pData["listOfValuesIsExternal"].toBool())
                        scope = LovScope::Controller;
                    pElement->setGlobalLov(pData["listOfValues"].toString(), scope);
                }
            }
            return pElement;
        }
        if (pData["type"].toString() == "int")
        {
            auto *pElement = new ElementInt(key,
                                            pData["label"].toString(),
                                            pData["order"].toString(),
                                            pData["hint"].toString()
                                           );
            if (pData.contains("value")) pElement->setValue(pData["value"].toLongLong(), false);
            if (pData.contains("min")) pElement->setMin(pData["min"].toLongLong(), false);
            if (pData.contains("max")) pElement->setMax(pData["max"].toLongLong(), false);
            if (pData.contains("step")) pElement->setStep(pData["step"].toLongLong(), false);
            if (pData.contains("format")) pElement->setFormat(pData["format"].toString(), false);
            if (pData.contains("autoupdate")) pElement->setAutoUpdate(pData["autoupdate"].toBool());
            if (pData.contains("directedit")) pElement->setDirectEdit(pData["directedit"].toBool());
            if (pData.contains("preicon")) pElement->setPreIcon(pData["preicon"].toString());
            if (pData.contains("posticon")) pElement->setPostIcon(pData["posticon"].toString());
            if (pData.contains("slider")) pElement->setSlider(IntToSlider(pData["slider"].toInt()), false);
            if (pData.contains("listOfValues"))
            {
                if (pData["listOfValues"].typeId() == QMetaType::QVariantList)
                {
                    QList ll  = pData["listOfValues"].toList();
                    foreach (auto line, ll)
                    {
                        long i = line.toList()[0].toInt();
                        pElement->lovAdd(i, line.toList()[1].toString());
                    }
                }
                else
                {
                    LovScope scope = LovScope::Module;
                    if (pData.contains("listOfValuesIsExternal") && pData["listOfValuesIsExternal"].toBool())
                        scope = LovScope::Controller;
                    pElement->setGlobalLov(pData["listOfValues"].toString(), scope);
                }
            }
            return pElement;
        }
        if (pData["type"].toString() == "float")
        {
            auto *pElement = new ElementFloat(key,
                                              pData["label"].toString(),
                                              pData["order"].toString(),
                                              pData["hint"].toString()
                                             );
            if (pData.contains("value")) pElement->setValue(pData["value"].toDouble(), false);
            if (pData.contains("min")) pElement->setMin(pData["min"].toDouble(), false);
            if (pData.contains("max")) pElement->setMax(pData["max"].toDouble(), false);
            if (pData.contains("step")) pElement->setStep(pData["step"].toDouble(), false);
            if (pData.contains("format")) pElement->setFormat(pData["format"].toString(), false);
            if (pData.contains("autoupdate")) pElement->setAutoUpdate(pData["autoupdate"].toBool());
            if (pData.contains("directedit")) pElement->setDirectEdit(pData["directedit"].toBool());
            if (pData.contains("preicon")) pElement->setPreIcon(pData["preicon"].toString());
            if (pData.contains("posticon")) pElement->setPostIcon(pData["posticon"].toString());
            if (pData.contains("slider")) pElement->setSlider(IntToSlider(pData["slider"].toInt()), false);
            if (pData.contains("listOfValues"))
            {
                if (pData["listOfValues"].typeId() == QMetaType::QVariantList)
                {
                    QList ll  = pData["listOfValues"].toList();
                    foreach (auto line, ll)
                    {
                        pElement->lovAdd(line.toList()[0].toDouble(), line.toList()[1].toString());
                    }
                }
                else
                {
                    LovScope scope = LovScope::Module;
                    if (pData.contains("listOfValuesIsExternal") && pData["listOfValuesIsExternal"].toBool())
                        scope = LovScope::Controller;
                    pElement->setGlobalLov(pData["listOfValues"].toString(), scope);
                }
            }
            return pElement;
        }
        if (pData["type"].toString() == "img")
        {
            auto *pElement = new ElementImg(key,
                                            pData["label"].toString(),
                                            pData["order"].toString(),
                                            pData["hint"].toString()
                                           );
            // The dumper nests all of this under "value" (see
            // ElementJsonDumper::visit(ElementImg*, ...)), unlike the
            // scalar element types above where "value" is a direct field.
            QVariantMap v = pData["value"].toMap();
            ImgData dta;

            if (v.contains("urljpeg")) dta.mUrlJpeg = v["urljpeg"].toString();
            if (v.contains("urlfits")) dta.mUrlFits = v["urlfits"].toString();
            if (v.contains("urloverlay")) dta.mUrlOverlay = v["urloverlay"].toString();
            if (v.contains("urlthumbnail")) dta.mUrlThumbnail = v["urlthumbnail"].toString();
            if (v.contains("height")) dta.height = v["height"].toInt();
            if (v.contains("width")) dta.width = v["width"].toInt();
            if (v.contains("channels")) dta.channels = v["channels"].toInt();

            const QVariantList minList = v["min"].toList();
            const QVariantList maxList = v["max"].toList();
            const QVariantList meanList = v["mean"].toList();
            const QVariantList medianList = v["median"].toList();
            const QVariantList stddevList = v["stddev"].toList();
            for (int i = 0; i < dta.channels && i < 3; i++)
            {
                if (i < minList.size()) dta.min[i] = minList[i].toDouble();
                if (i < maxList.size()) dta.max[i] = maxList[i].toDouble();
                if (i < meanList.size()) dta.mean[i] = meanList[i].toDouble();
                if (i < medianList.size()) dta.median[i] = medianList[i].toDouble();
                if (i < stddevList.size()) dta.stddev[i] = stddevList[i].toDouble();
            }

            if (v.contains("snr")) dta.SNR = v["snr"].toDouble();
            if (v.contains("hfravg")) dta.HFRavg = v["hfravg"].toDouble();
            if (v.contains("hfravgdev")) dta.HFRavgDev = v["hfravgdev"].toDouble();
            if (v.contains("stars")) dta.starsCount = v["stars"].toDouble();
            if (v.contains("issolved")) dta.isSolved = v["issolved"].toBool();
            if (v.contains("solverra")) dta.solverRA = v["solverra"].toDouble();
            if (v.contains("solverde")) dta.solverDE = v["solverde"].toDouble();
            if (v.contains("solverorientation")) dta.solverOrientation = v["solverorientation"].toDouble();
            if (v.contains("solverpixscale")) dta.solverPixscale = v["solverpixscale"].toDouble();
            if (v.contains("solverfieldwidth")) dta.solverFieldWidth = v["solverfieldwidth"].toDouble();
            if (v.contains("solverfieldheight")) dta.solverFieldHeight = v["solverfieldheight"].toDouble();
            if (v.contains("solverflipped")) dta.solverFlipped = v["solverflipped"].toBool();
            if (v.contains("sampling")) dta.sampling = v["sampling"].toDouble();

            if (v.contains("alternates"))
            {
                for (const QVariant &a : v["alternates"].toList())
                    dta.mAlternates.append(a.toString());
            }

            if (v.contains("histogram"))
            {
                const QVariantList hist = v["histogram"].toList();
                for (int i = 0; i < dta.channels && i < 3 && i < hist.size(); i++)
                {
                    for (const QVariant &bucket : hist[i].toList())
                    {
                        const QVariantList b = bucket.toList();
                        dta.histogram[i].append(b.isEmpty() ? 0.0 : b[0].toDouble());
                    }
                }
            }

            pElement->setValue(dta, false);
            if (v.contains("showstats")) pElement->setShowStats(v["showstats"].toBool());

            return pElement;
        }

        if (pData["type"].toString() == "video")
        {
            auto *pElement = new ElementVideo(key,
                                              pData["label"].toString(),
                                              pData["order"].toString(),
                                              pData["hint"].toString()
                                             );
            if (pData.contains("value")) pElement->setValue(VariantMapToVideoData(pData["value"].toMap()), false);
            return pElement;
        }

        if (pData["type"].toString() == "prg")
        {

            auto *pElement = new ElementPrg(key,
                                            pData["label"].toString(),
                                            pData["order"].toString(),
                                            pData["hint"].toString()
                                           );
            if (!pData.contains("prgtype"))
            {
                qDebug() << "Progress defined without type " << pElement->label() << " set default to bar";
            }
            else
            {
                if (pData["prgtype"].toString() == "bar") pElement->setPrgType(bar);
                if (pData["prgtype"].toString() == "spinner") pElement->setPrgType(spinner);
            }
            if (pData.contains("value")) pElement->setPrgValue(pData["value"].toDouble(), false);
            if (pData.contains("dynlabel")) pElement->setDynLabel(pData["dynlabel"].toString(), false);
            return pElement;
        }
        if (pData["type"].toString() == "date")
        {
            auto *pElement = new ElementDate(key,
                                             pData["label"].toString(),
                                             pData["order"].toString(),
                                             pData["hint"].toString()
                                            );
            QDate d;
            d.setDate(pData["year"].toInt(), pData["month"].toInt(), pData["day"].toInt());
            if (pData.contains("autoupdate")) pElement->setAutoUpdate(pData["autoupdate"].toBool());
            if (pData.contains("directedit")) pElement->setDirectEdit(pData["directedit"].toBool());
            if (pData.contains("badge")) pElement->setBadge(pData["badge"].toBool());
            pElement->setValue(d, false);
            return pElement;
        }
        if (pData["type"].toString() == "time")
        {
            auto *pElement = new ElementTime(key,
                                             pData["label"].toString(),
                                             pData["order"].toString(),
                                             pData["hint"].toString()
                                            );
            QTime t;
            if (pData.contains("autoupdate")) pElement->setAutoUpdate(pData["autoupdate"].toBool());
            if (pData.contains("directedit")) pElement->setDirectEdit(pData["directedit"].toBool());
            if (pData.contains("badge")) pElement->setBadge(pData["badge"].toBool());
            if (pData.contains("usems")) pElement->setUseMs(pData["usems"].toBool());
            if (pElement->getUseMs())
            {
                t.setHMS(pData["hh"].toInt(), pData["mm"].toInt(), pData["ss"].toInt(), pData["ms"].toInt());
            }
            else
            {
                t.setHMS(pData["hh"].toInt(), pData["mm"].toInt(), pData["ss"].toInt(), 0);
            }
            pElement->setValue(t, false);
            return pElement;
        }
        if (pData["type"].toString() == "datetime")
        {
            auto *pElement = new ElementDateTime(key,
                                                 pData["label"].toString(),
                                                 pData["order"].toString(),
                                                 pData["hint"].toString()
                                                );
            QDate d;
            QTime t;
            QDateTime dt;
            d.setDate(pData["year"].toInt(), pData["month"].toInt(), pData["day"].toInt());
            if (pData.contains("autoupdate")) pElement->setAutoUpdate(pData["autoupdate"].toBool());
            if (pData.contains("directedit")) pElement->setDirectEdit(pData["directedit"].toBool());
            if (pData.contains("badge")) pElement->setBadge(pData["badge"].toBool());
            d.setDate(pData["year"].toInt(), pData["month"].toInt(), pData["day"].toInt());
            t.setHMS(pData["hh"].toInt(), pData["mm"].toInt(), pData["ss"].toInt(), pData["ms"].toInt());
            dt.setDate(d);
            dt.setTime(t);
            pElement->setValue(dt, false);
            return pElement;
        }


        qDebug() << "Unknown Element type " << pData["label"].toString() << ":" << pData["type"].toString() << "-" <<
                 pData["label"].toString();
    }


    qDebug() << "createElement - Can't guess element type " << pData["label"].toString();
    return nullptr;

}

ValueBase *ValueFactory::createValue(ElementBase * &pElement)
{
    if (pElement->getType() == "string")
    {
        auto *pValue = new ValueString(pElement);
        pValue->updateValue();
        return pValue;
    }
    if (pElement->getType() == "int")
    {
        auto *pValue = new ValueInt(pElement);
        pValue->updateValue();
        return pValue;
    }
    if (pElement->getType() == "bool")
    {
        auto *pValue = new ValueBool(pElement);
        pValue->updateValue();
        return pValue;
    }
    if (pElement->getType() == "float")
    {
        auto *pValue = new ValueFloat(pElement);
        pValue->updateValue();
        return pValue;
    }
    if (pElement->getType() == "prg")
    {
        auto *pValue = new ValuePrg(pElement);
        pValue->updateValue();
        return pValue;
    }
    if (pElement->getType() == "video")
    {
        auto *pValue = new ValueVideo(pElement);
        pValue->updateValue();
        return pValue;
    }
    if (pElement->getType() == "img")
    {
        auto *pValue = new ValueImg(pElement);
        pValue->updateValue();
        return pValue;
    }
    if (pElement->getType() == "light")
    {
        auto *pValue = new ValueLight(pElement);
        pValue->updateValue();
        return pValue;
    }
    if (pElement->getType() == "date")
    {
        auto *pValue = new ValueDate(pElement);
        pValue->updateValue();
        return pValue;
    }
    if (pElement->getType() == "time")
    {
        auto *pValue = new ValueTime(pElement);
        pValue->updateValue();
        return pValue;
    }
    if (pElement->getType() == "datetime")
    {
        auto *pValue = new ValueDateTime(pElement);
        pValue->updateValue();
        return pValue;
    }

    qDebug() << "createValue - Unhandled element type " << pElement->getType();

    return nullptr;

}


}
