#ifndef SOLVERPROFILES_h_
#define SOLVERPROFILES_h_
// Standalone mirror of StellarSolver::getBuiltInProfiles() (issue #259) -
// StellarSolver::getBuiltInProfiles() is a real, out-of-line class method
// (libstellarsolver6.so), so calling it directly would pull the whole
// solving engine into every module process again, exactly what #259 is
// about undoing (StellarSolver only belongs in the ostsolverhost child
// process now - see solverhost.cpp). SSolver::Parameters itself stays a
// plain, header-only struct (every field has its own in-class default,
// only its own convertToMap()/convertFromMap() are out-of-line, and
// solverhostprotocol.h's own parametersToJson()/parametersFromJson() no
// longer call those either) - so building one by hand here costs nothing
// at link time.
//
// Field-for-field copy of stellarsolver.cpp's own getBuiltInProfiles(),
// version 2.8 (the version this project builds against) - only the
// fields each profile actually overrides are set, same as upstream.
// Re-sync this if a future StellarSolver upgrade changes that list.
#include <stellarsolver.h>
#include <QList>

inline QList<SSolver::Parameters> builtInSolverProfiles()
{
    QList<SSolver::Parameters> profiles;

    SSolver::Parameters defaultProfile;
    defaultProfile.listName = "1-Default";
    defaultProfile.description = "Default profile. Generic and not optimized for any specific purpose.";
    profiles.append(defaultProfile);

    SSolver::Parameters singleThreadSolving;
    singleThreadSolving.listName = "2-SingleThreadSolving";
    singleThreadSolving.description = "Profile intended for Plate Solving telescopic sized images in a single CPU Thread";
    singleThreadSolving.multiAlgorithm = SSolver::NOT_MULTI;
    singleThreadSolving.minwidth = 0.1;
    singleThreadSolving.maxwidth = 10;
    singleThreadSolving.keepNum = 50;
    singleThreadSolving.initialKeep = 500;
    singleThreadSolving.maxEllipse = 1.5;
    singleThreadSolving.convFilterType = SSolver::CONV_GAUSSIAN;
    singleThreadSolving.fwhm = 4;
    profiles.append(singleThreadSolving);

    SSolver::Parameters parLargeSolving;
    parLargeSolving.listName = "3-LargeScaleSolving";
    parLargeSolving.description = "Profile intended for Plate Solving camera lens sized images";
    parLargeSolving.minwidth = 10;
    parLargeSolving.maxwidth = 180;
    parLargeSolving.keepNum = 50;
    parLargeSolving.initialKeep = 500;
    parLargeSolving.maxEllipse = 1.5;
    parLargeSolving.convFilterType = SSolver::CONV_GAUSSIAN;
    parLargeSolving.fwhm = 4;
    profiles.append(parLargeSolving);

    SSolver::Parameters parSmallSolving;
    parSmallSolving.listName = "4-SmallScaleSolving";
    parSmallSolving.description = "Profile intended for Plate Solving telescopic sized images";
    parSmallSolving.minwidth = 0.1;
    parSmallSolving.maxwidth = 10;
    parSmallSolving.keepNum = 50;
    parSmallSolving.initialKeep = 500;
    parSmallSolving.maxEllipse = 1.5;
    parSmallSolving.convFilterType = SSolver::CONV_GAUSSIAN;
    parSmallSolving.fwhm = 4;
    profiles.append(parSmallSolving);

    SSolver::Parameters allStars;
    allStars.listName = "5-AllStars";
    allStars.description = "Profile for the source extraction of all the stars in an image.";
    allStars.maxEllipse = 1.5;
    allStars.convFilterType = SSolver::CONV_GAUSSIAN;
    allStars.fwhm = 2;
    allStars.r_min = 2;
    profiles.append(allStars);

    SSolver::Parameters smallStars;
    smallStars.listName = "6-SmallSizedStars";
    smallStars.description = "Profile optimized for source extraction of smaller stars.";
    smallStars.maxEllipse = 1.5;
    smallStars.convFilterType = SSolver::CONV_GAUSSIAN;
    smallStars.fwhm = 2;
    smallStars.r_min = 2;
    smallStars.maxSize = 5;
    smallStars.initialKeep = 500;
    smallStars.saturationLimit = 80;
    profiles.append(smallStars);

    SSolver::Parameters mid;
    mid.listName = "7-MidSizedStars";
    mid.description = "Profile optimized for source extraction of medium sized stars.";
    mid.maxEllipse = 1.5;
    mid.minarea = 20;
    mid.convFilterType = SSolver::CONV_GAUSSIAN;
    mid.fwhm = 4;
    mid.r_min = 5;
    mid.removeDimmest = 20;
    mid.minSize = 2;
    mid.maxSize = 10;
    mid.initialKeep = 500;
    mid.saturationLimit = 80;
    profiles.append(mid);

    SSolver::Parameters big;
    big.listName = "8-BigSizedStars";
    big.description = "Profile optimized for source extraction of larger stars.";
    big.maxEllipse = 1.5;
    big.minarea = 40;
    big.convFilterType = SSolver::CONV_GAUSSIAN;
    big.fwhm = 8;
    big.r_min = 20;
    big.minSize = 5;
    big.initialKeep = 500;
    big.removeDimmest = 50;
    profiles.append(big);

    return profiles;
}

#endif
