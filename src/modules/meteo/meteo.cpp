#include "meteo.h"
#include "version.cc"

Meteo *initialize(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
{
    Meteo *basemodule = new Meteo(name, label, profile, availableModuleLibs);
    return basemodule;
}

Meteo::Meteo(QString name, QString label, QString profile, QVariantMap availableModuleLibs)
    : IndiModule(name, label, profile, availableModuleLibs)

{

    loadOstPropertiesFromFile(":meteo.json");
    setMetadata("thisGithash", QString::fromStdString(Version::GIT_SHA1));
    setMetadata("thisGitdate", QString::fromStdString(Version::GIT_DATE));
    setMetadata("thisGitmessage", QString::fromStdString(Version::GIT_COMMIT_SUBJECT));
    setMetadata("description", "Meteo module");
    setMetadata("thisversion", QString::fromStdString(Version::GIT_TAG));
    setMetadata("template", "meteo");

    giveMeAParms();
    giveMeAnActions();
    connectIndi();
    connectAllDevices();

    OST::ElementInt* i = new OST::ElementInt("interval", "Refresh interval (s)", "0", "");
    i->setValue(5, false);
    i->setDirectEdit(true);
    i->setAutoUpdate(true);
    getProperty("parms")->addElt( i);
    i = new OST::ElementInt("histo", "Keep x values", "0", "");
    i->setValue(10, false);
    i->setDirectEdit(true);
    i->setAutoUpdate(true);
    getProperty("parms")->addElt( i);

    OST::ElementBool* b = new OST::ElementBool("reset", "Reset", "0", "");
    getProperty("actions")->addElt( b);
    b->setValue(false, false);
    b->setDirectEdit(true);
    b->setAutoUpdate(true);


    connect(&mTimer, &QTimer::timeout, this, &Meteo::OnTimer);
    mTimer.start(getInt("parms", "interval") * 1000);

}

Meteo::~Meteo()
{

}
void Meteo::onExternalEvent(OST::ExtEvent event)
{

    // onExternalEventBase already applied the incoming SV value before this
    // runs - a toggle-off click (same key, false) must not re-run the
    // action, same fix as every other module's "actions" property.
    if (event.ev == OST::ExtEvType::SV && event.prpkey == "actions" && getBool(event.prpkey, event.eltkey))
    {
        getProperty("actions")->setState(OST::Busy, true);
        getEltBool("actions", "reset")->setValue(true, true);
        if (event.eltkey == "reset")
        {
            getEltBool("actions", "reset")->setValue(false, true);
            getProperty("commongraph")->clearGrid();
            for (int i = 0; i < getProperty("selection")->getGrid().size(); i++)
            {
                QString propname = getString("selection", "dpv", i);
                getProperty(propname)->clearGrid();
            }
            logInfo("History data cleared");
        }
        getEltBool("actions", "reset")->setValue(false, true);
        getProperty("actions")->setState(OST::Ok, true);

    }

    if (event.ev == OST::ExtEvType::SV && event.prpkey == "parms")
    {
        if (event.eltkey == "interval")
        {
            mTimer.stop();
            mTimer.start(getInt("parms", "interval") * 1000);
        }
    }

    if (event.prpkey == "selection")
    {
        //get elements data from event data
        QJsonObject e =
            event.data["m"].toObject()[this->getModuleName()].toObject()["p"].toObject()[event.prpkey].toObject()["e"].toObject();

        if (event.ev == OST::ExtEvType::GC)
        {
            getProperty(event.prpkey)->newLine(e.toVariantMap());
            QString id = getString("selection", "dpv", getProperty("selection")->getGrid().size() - 1);
            declareNewGraph(id);
        }
        if (event.ev == OST::ExtEvType::GD)
        {
            QString id = getString("selection", "dpv", event.line);
            getStore()[event.prpkey]->deleteLine(event.line);
            deleteOstProperty(id);

        }
    }

    if (event.ev == OST::ExtEvType::I3 && event.prpkey == "search")
    {
        updateSearchList();
    }

    if (event.ev == OST::ExtEvType::I4 && event.prpkey == "search")
    {
        addMeasure(getString("search", "dpvsearchid"));
    }

}
void Meteo::newProperty(INDI::Property property)
{
    if (property.getType() == INDI_NUMBER)
    {
        INDI::PropertyNumber n = property;
        for (unsigned int i = 0; i < n.count(); i++)
        {
            QString propname = QString(n.getDeviceName()) +  "-" + n.getName() + "-" + n[i].getName();
            QString lab = QString(n.getDeviceName()) + "-" +  n.getLabel() + "-" + n[i].getLabel();
            double value = n[i].getValue();

            // Issue #294 - mAvailableMeasures is also read/written from
            // the main thread (updateSearchList()/addMeasure(), via
            // onExternalEvent()), and declareNewGraph() calls `new
            // OST::PropertyMulti`/`new OST::ElementFloat` when it needs
            // to create a new graph - both need to happen on the main
            // thread (see invokeOnMainThread()'s own comment in
            // indimodule.h), not this module's own INDI client thread.
            invokeOnMainThread([this, propname, lab, value]()
            {
                if (!mAvailableMeasures.contains(propname))
                {
                    mAvailableMeasures[propname] = lab;
                    /*this goes too fast and kills everything - we'll se that later as we dont really need that
                    getEltString("selection", "dpv")->lovAdd(propname, lab);*/

                    //logInfo(lab);
                }
                QStringList propnames;
                for (int i = 0; i < getProperty("selection")->getGrid().size(); i++)
                {
                    propnames.append(getString("selection", "dpv", i));
                }
                if ( propnames.contains(propname))
                {
                    declareNewGraph(propname);
                    getEltFloat(propname, "time")->setValue(QDateTime::currentDateTime().toMSecsSinceEpoch(), false);
                    getEltFloat(propname, propname)->setValue(value, false);
                }
            });
        }
    }


}
void Meteo::updateProperty(INDI::Property property)
{
    // Chain up: IndiModule::updateProperty() refreshes devices.*'s own LOV
    // on a CONNECTION change (issue #231) - overriding this method
    // entirely, as this one does, otherwise silently skips that.
    IndiModule::updateProperty(property);

    if (property.getType() == INDI_NUMBER)
    {
        INDI::PropertyNumber n = property;
        for (unsigned int i = 0; i < n.count(); i++)
        {
            QString propname = QString(n.getDeviceName()) +  "-" + n.getName() + "-" + n[i].getName();
            double value = n[i].getValue();

            // Issue #294 - same reasoning as newProperty() above:
            // declareNewGraph() can create a new OST::PropertyMulti, and
            // the writes below must land on the same model object.
            invokeOnMainThread([this, propname, value]()
            {
                QStringList propnames;
                for (int i = 0; i < getProperty("selection")->getGrid().size(); i++)
                {
                    propnames.append(getString("selection", "dpv", i));
                }
                if ( propnames.contains(propname))
                {
                    declareNewGraph(propname);
                    getProperty(propname)->setGridLimit(getInt("parms", "histo"));
                    getEltFloat(propname, "time")->setValue(QDateTime::currentDateTime().toMSecsSinceEpoch(), false);
                    getEltFloat(propname, propname)->setValue(value, false);
                }
            });
        }
    }

}
void Meteo::initIndi()
{
    connectIndi();
}
void Meteo::OnTimer()
{

    for (int i = 0; i < getProperty("selection")->getGrid().size(); i++)
    {
        QString propname = getString("selection", "dpv", i);
        QString commongraph = getString("selection", "commongraph", i);
        declareNewGraph(propname);
        if (getStore().contains(propname))
        {
            getProperty(propname)->setGridLimit(getInt("parms", "histo"));
            getEltFloat(propname, "time")->setValue(QDateTime::currentDateTime().toMSecsSinceEpoch(), true);
            getProperty(propname)->push();
            if (!commongraph.isEmpty())
            {
                OST::GraphDefs gd = getProperty("commongraph")->getGraphDefs();
                QVariantMap gp = gd.params;
                QVariantMap mapping = gp["mapping"].toMap();
                QVariantMap graphColors = gp["graphColors"].toMap();
                QVariantMap colors;
                colors["R"] = (int)getInt("selection", "rgb-r", i);
                colors["G"] = (int)getInt("selection", "rgb-g", i);
                colors["B"] = (int)getInt("selection", "rgb-b", i);
                mapping[propname] = commongraph;
                graphColors[propname] = colors ;
                gp["mapping"] = mapping;
                gp["graphColors"] = graphColors;
                gd.params = gp;
                getProperty("commongraph")->setGraphDefs(gd);
                getEltDateTime("commongraph", "D")->setValue(QDateTime::currentDateTime(), false);
                getEltString("commongraph", "S")->setValue(propname, false);
                getEltFloat("commongraph", "Y")->setValue(getFloat(propname, propname));
                getProperty("commongraph")->push();
            }
        }
    }
}
void Meteo::declareNewGraph(const QString  &pName)
{
    if (getStore().contains(pName))
    {
        return;
    }
    if (!mAvailableMeasures.contains(pName))
    {
        logInfo("Can't follow " + pName + " at the moment");
        return;
    }
    QString lab = mAvailableMeasures[pName];
    OST::PropertyMulti* pm = new OST::PropertyMulti(pName, lab, OST::ReadOnly, "Measures", lab, 0, false, true);
    pm->setShowGrid(false);
    pm->setGridLimit(getInt("parms", "histo"));
    pm->setShowElts(false);
    auto* t = new OST::ElementFloat("time", "Time", "00", "");
    pm->addElt( t);
    t = new OST::ElementFloat(pName, pName, "10", "");
    pm->addElt( t);

    OST::GraphDefs def;
    def.type = OST::GraphType::DY;
    def.params["D"] = "time";
    def.params["Y"] = pName;
    pm->setGraphDefs(def);

    createProperty(pm);

    pm->sendDump();

}
void Meteo::updateSearchList(void)
{
    QString sid = getString("search", "dpvsearchid");
    QString slab = getString("search", "dpvsearchlab");
    qDebug() << "updateSearchList" << sid << slab;
    logInfo("Searching " + sid + "/" + slab);
    getProperty("search")->clearGrid();

    for (auto i = mAvailableMeasures.cbegin(), end = mAvailableMeasures.cend(); i != end; ++i)
    {
        if ((i.key().toUpper().contains(sid)) || (i.value().toUpper().contains(slab)))
        {
            getEltString("search", "dpvsearchid")->setValue(i.key(), false);
            getEltString("search", "dpvsearchlab")->setValue(i.value(), false);
            getProperty("search")->push();
        }
    }


}

void Meteo::addMeasure(QString s)
{
    for (auto i = mAvailableMeasures.cbegin(), end = mAvailableMeasures.cend(); i != end; ++i)
    {
        if (i.key() == s)
        {
            logInfo("Adding " + s);
            getEltString("selection", "dpv")->setValue(i.key(), false);
            getProperty("selection")->push();
        }
    }
}
