#include "solver.h"
#include <cmath>
/*!
 * ... ...
 */
Solver::Solver()
{
}


Solver::~Solver()
{
}

void Solver::ResetSolver(FITSImage::Statistic &stats, uint8_t *m_ImageBuffer)
{
    //sendMessage( "Reset solver";
    mImgWidth = stats.width;
    mImgHeight = stats.height;

    HFRavg = 99;
    HFRavgDev = 0;
    HFRavgZone.clear();
    HFRavgDevZone.clear();
    thetaAvgZone.clear();
    thetaDevAvgZone.clear();
    aAxeAvgZone.clear();
    bAxeAvgZone.clear();
    eAxeAvgZone.clear();
    HFRavgCount.clear();
    for (int i = 0; i < HFRZones * HFRZones; i++ )
    {
        HFRavgCount.append(0);
        HFRavgZone.append(99);
        HFRavgDevZone.append(0);
        thetaAvgZone.append(99);
        thetaDevAvgZone.append(99);
        aAxeAvgZone.append(99);
        bAxeAvgZone.append(99);
        eAxeAvgZone.append(99);
    }
    //delete stellarSolver;
    stellarSolver.loadNewImageBuffer(stats, m_ImageBuffer);
    //stellarSolver = new StellarSolver(stats, m_ImageBuffer);
    //stellarSolver.moveToThread(this->thread());
    //stellarSolver.setParent(this);
    stellarSolverProfiles = StellarSolver::getBuiltInProfiles();
}
void Solver::ResetSolver(FITSImage::Statistic &stats, uint8_t *m_ImageBuffer, int zones)
{
    HFRZones = zones;
    ResetSolver(stats, m_ImageBuffer);
}
void Solver::FindStars(Parameters param)
{
    connect(&stellarSolver, &StellarSolver::logOutput, this, &Solver::sslogOutput,  Qt::UniqueConnection);
    connect(&stellarSolver, &StellarSolver::ready,     this, &Solver::ssReadySEP,   Qt::UniqueConnection);
    connect(&stellarSolver, &StellarSolver::finished,  this, &Solver::ssFinished,   Qt::UniqueConnection);


    //QList<Parameters> params = stellarSolver.getBuiltInProfiles();
    stellarSolver.setParameters(param);
    //stellarSolver.clearSubFrame();
    stellarSolver.setProperty("ProcessType", EXTRACT_WITH_HFR);
    //stellarSolver.setProperty("ProcessType",SOLVE);
    stellarSolver.setProperty("ExtractorType", EXTRACTOR_INTERNAL);
    stellarSolver.setProperty("SolverType", SOLVER_STELLARSOLVER);

    //stellarSolver.setProperty("SolverType",SOLVER_STELLARSOLVER);
    stellarSolver.setProperty("LogToFile", true);
    //stellarSolver.setProperty("UseScale", false);
    //stellarSolver.setProperty("UsePosition", false);
    // Log level/filename used to be hardcoded here, including a stale
    // machine-specific absolute path - removed (issue #277) so a caller's
    // own setLogLevel()/setSSLogLevel()/LogFileName on stellarSolver
    // (set before calling FindStars()/SolveStars() or IndiModule's
    // findStars()/solveField()) actually sticks instead of being
    // silently overwritten here.
    //stellarSolver.setLoadWCS(false);
    //stellarSolver.setParameters();
    //qDebug() << "SS command string " << stellarSolver.getCommandString();
    //QEventLoop loop;
    //connect(stellarSolver, &StellarSolver::finished, &loop, &QEventLoop::quit);
    //stellarSolver.extract(true);
    stellarSolver.start();
    //loop.exec(QEventLoop::ExcludeUserInputEvents);
    //IDLog("IMG stellarSolver SEP Start\n");


    //sendMessage( "SS command string into solver" << stellarSolver.getCommandString().toStdString();

    //stellarSolver.extract(true);
    if (stellarSolver.failed()) sendMessage( "SS Failed");

}
void Solver::SolveStars(Parameters param)
{
    connect(&stellarSolver, &StellarSolver::logOutput, this, &Solver::sslogOutput,  Qt::UniqueConnection);
    connect(&stellarSolver, &StellarSolver::ready,     this, &Solver::ssReadySolve, Qt::UniqueConnection);
    connect(&stellarSolver, &StellarSolver::finished,  this, &Solver::ssFinished,   Qt::UniqueConnection);


    //QList<Parameters> params = stellarSolver.getBuiltInProfiles();
    stellarSolver.setParameters(param);
    //stellarSolver.clearSubFrame();
    //stellarSolver.setProperty("ProcessType",EXTRACT_WITH_HFR);
    stellarSolver.setProperty("ProcessType", SOLVE);
    stellarSolver.setProperty("ExtractorType", EXTRACTOR_INTERNAL);
    stellarSolver.setProperty("SolverType", SOLVER_STELLARSOLVER);

    //stellarSolver.setProperty("SolverType",SOLVER_STELLARSOLVER);
    stellarSolver.setProperty("LogToFile", true);
    //stellarSolver.setProperty("UseScale", false);
    //stellarSolver.setProperty("UsePosition", false);
    // See FindStars()'s own comment - log level/filename no longer forced
    // here either.
    //stellarSolver.setLoadWCS(false);
    //stellarSolver.setParameters();
    //qDebug() << "SS command string " << stellarSolver.getCommandString();
    //QEventLoop loop;
    //connect(stellarSolver, &StellarSolver::finished, &loop, &QEventLoop::quit);
    //stellarSolver.extract(true);
    stellarSolver.start();
    //loop.exec(QEventLoop::ExcludeUserInputEvents);
    //IDLog("IMG stellarSolver SEP Start\n");


    //sendMessage( "SS command string into solver" << stellarSolver.getCommandString().toStdString();

    //stellarSolver.extract(true);
    if (stellarSolver.failed()) sendMessage( "SS Failed");

}


void Solver::ssFinished()
{
    disconnect(&stellarSolver, &StellarSolver::finished,  this, &Solver::ssFinished);
    disconnect(&stellarSolver, &StellarSolver::logOutput, this, &Solver::sslogOutput);
}
void Solver::ssReadySEP()
{
    disconnect(&stellarSolver, &StellarSolver::ready, this, &Solver::ssReadySEP);
    if (stellarSolver.failed())
    {
        emit failSEP();
        return;
    }

    //sendMessage( "SSolver ready SEP";
    stars = stellarSolver.getStarList();
    double hfrMean = 0, hfrM2 = 0;
    QVector<double> hfrZoneM2(HFRZones * HFRZones, 0.0);
    for (int i = 0; i < stars.size(); i++)
    {
        /* global Welford */
        double delta = stars[i].HFR - hfrMean;
        hfrMean += delta / (i + 1);
        hfrM2   += delta * (stars[i].HFR - hfrMean);

        /* zoning */
        int starColumn = HFRZones * stars[i].x / mImgWidth;
        int starLine = HFRZones * stars[i].y / mImgHeight;
        int zone = starLine * HFRZones + starColumn;

        double zoneDelta = stars[i].HFR - HFRavgZone[zone];
        HFRavgZone[zone] = (HFRavgCount[zone] * HFRavgZone[zone] + stars[i].HFR) / (HFRavgCount[zone] + 1);
        hfrZoneM2[zone] += zoneDelta * (stars[i].HFR - HFRavgZone[zone]);

        thetaAvgZone[zone] = (HFRavgCount[zone] * thetaAvgZone[zone] + stars[i].theta) / (HFRavgCount[zone] + 1);
        aAxeAvgZone[zone] = (HFRavgCount[zone] * aAxeAvgZone[zone] + stars[i].a) / (HFRavgCount[zone] + 1);
        bAxeAvgZone[zone] = (HFRavgCount[zone] * bAxeAvgZone[zone] + stars[i].b) / (HFRavgCount[zone] + 1);
        eAxeAvgZone[zone] = aAxeAvgZone[zone] / bAxeAvgZone[zone];
        HFRavgCount[zone]++;
    }
    HFRavg    = static_cast<float>(hfrMean);
    HFRavgDev = static_cast<float>(stars.size() > 1 ? std::sqrt(hfrM2 / stars.size()) : 0.0);
    for (int i = 0; i < HFRZones * HFRZones; i++)
        HFRavgDevZone[i] = static_cast<float>(HFRavgCount[i] > 1 ? std::sqrt(hfrZoneM2[i] / HFRavgCount[i]) : 0.0);
    //theta dev
    HFRavgCount.clear();
    for (int i = 0; i < HFRZones * HFRZones; i++ )
    {
        HFRavgCount.append(0);
    }
    for (int i = 0; i < stars.size(); i++)
    {
        int starColumn = HFRZones * stars[i].x / mImgWidth;
        int starLine = HFRZones * stars[i].y / mImgHeight;
        int zone = starLine * HFRZones + starColumn;

        thetaDevAvgZone[zone] = (HFRavgCount[zone] * thetaDevAvgZone[zone] + (stars[i].theta - thetaAvgZone[zone]) *
                                 (stars[i].theta - thetaAvgZone[zone])) /
                                (HFRavgCount[zone] + 1);

        HFRavgCount[zone]++;
    }
    for (int i = 0; i < HFRZones * HFRZones; i++ )
    {
        thetaDevAvgZone[i] = sqrt(thetaDevAvgZone[i]);
    }
    //sendMessage( "SSolver Ready : HFRavg = " + QString::number(HFRavg));
    emit successSEP();
    return;
}

void Solver::ssReadySolve()
{
    disconnect(&stellarSolver, &StellarSolver::ready, this, &Solver::ssReadySolve);
    if (stellarSolver.failed() || !stellarSolver.solvingDone())
    {
        emit failSolve();
        return;
    }
    emit successSolve();
}
void Solver::sslogOutput(QString text)
{
    emit solverLog(text);
}
void Solver::sendMessage(const QString &pMessage)
{
    // Same solverLog signal as sslogOutput() right above - already wired
    // up by navigator.cpp/polar.cpp - instead of a raw qDebug() that only
    // ever reached server stdout, invisible to any connected client.
    QString messageWithDateTime = "[" + QDateTime::currentDateTime().toString(Qt::ISODateWithMs) + "]-" + pMessage;
    emit solverLog(messageWithDateTime);
}
