#ifndef INDIBUSCLIENT_h_
#define INDIBUSCLIENT_h_
#include <QObject>
#include <QSet>
#include <baseclient.h>
#include <basedevice.h>

// Controller's own persistent, event-driven connection to the INDI bus -
// separate from IndiModule's per-module INDI::BaseClient (every concrete
// module keeps its own, see libs/indimodule.h - this does not replace or
// touch that). This one belongs to Controller alone and replaces the
// fixed-timeout indi_getprop/indi_setprop CLI snapshots it used before:
// a device is known the instant the bus actually announces it, whether
// that takes 50ms (a simulator) or several seconds (real hardware on a
// slow link) - no guessed delay, no retry, no race between two
// independent queries asking the same question.
//
// Every libindi callback below runs on INDI::BaseClient's own internal
// network thread (confirmed in its own header: "Upon connecting to an
// INDI server, it creates a dedicated thread to handle all incoming
// traffic"), never on Qt's main thread. Each override only reads
// INDI::BaseDevice data already delivered on that thread and emits a Qt
// signal carrying plain copied-out values (QString) - it never touches
// Controller's own state directly. Qt's auto connection then queues
// delivery onto Controller's thread (the signal is emitted from a
// thread other than the connected slot's), so every actual state
// mutation happens on the main thread like the rest of OST.
class IndiBusClient : public QObject, public INDI::BaseClient
{
        Q_OBJECT
    public:
        explicit IndiBusClient(QObject *parent = nullptr);

        // Called from Controller's own thread (not a callback) - the
        // normal, intended way to drive a BaseClient from application
        // code while its background thread delivers events, same
        // pattern every real INDI client (including IndiModule) uses.
        void requestConnectDevice(const QString &deviceName);
        void requestDisconnectDevice(const QString &deviceName);
        // CONFIG_PROCESS.CONFIG_LOAD - the standard INDI "reload my saved
        // config now" switch. Belt-and-suspenders against drivers that
        // don't reliably reload their own saved config on connect by
        // themselves (Gilles, 2026-11-11: suspected on certain drivers,
        // confirmed looking flaky on a filter wheel).
        void requestLoadConfig(const QString &deviceName);
        // Sets DEVICE_PORT.PORT - used right after a tier-2 (manually
        // paired USB-serial) driver registers, before it gets connected,
        // so it actually points at the port the user confirmed instead of
        // whatever default/autodetect the driver would otherwise try.
        void requestSetPort(const QString &deviceName, const QString &port);

    signals:
        void busConnected();
        void busDisconnected();
        void deviceRegistered(QString deviceName);
        void deviceGone(QString deviceName);
        // CONNECTION.CONNECT just turned OFF->ON, for any device -
        // regardless of who asked it to connect (us or some other
        // client), so the config-reload safety net above applies
        // uniformly. Fires once per actual transition, never on a
        // redundant re-announce of an already-connected device (e.g.
        // IndiModule::connectDevice() resends CONNECT=ON unconditionally
        // on every call - confirmed live: Inspector::initIndi() calls it
        // on every shoot, re-triggering a config reload that aborted an
        // exposure already in progress).
        void deviceConnected(QString deviceName);

    protected:
        void serverConnected() override;
        void serverDisconnected(int exitCode) override;
        void newDevice(INDI::BaseDevice dp) override;
        void removeDevice(INDI::BaseDevice dp) override;
        void updateProperty(INDI::Property property) override;

    private:
        // Last known CONNECT state per device, tracked from this same
        // network thread only (see class doc) - lets updateProperty()
        // tell a genuine transition apart from a re-announce of a state
        // that never actually changed.
        QSet<QString> _connectedDevices;
};
#endif
