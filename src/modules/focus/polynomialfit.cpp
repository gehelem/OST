/*
https://stackoverflow.com/questions/36522882/how-can-i-use-gsl-to-calculate-polynomial-regression-data-points
https://www.lost-infinity.com/fofi-a-free-automatic-telescope-focus-finder-software/
we should also have a look at this one :
https://www.lost-infinity.com/v-curve-fitting-with-a-hyperbolic-function/
*/


#include "polynomialfit.h"


#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <unistd.h>
#include <cstdlib>
#include <QtCore>


#include <gsl/gsl_fit.h>
#include <gsl/gsl_vector.h>
#include <gsl/gsl_matrix.h>
#include <gsl/gsl_min.h>
#include <gsl/gsl_multifit.h>

bool polynomialfit(int obs, int degree, double *dx, double *dy, double *store, double *chisq) /* n, p */
{
    gsl_multifit_linear_workspace *ws;
    gsl_matrix *cov, *X;
    gsl_vector *y, *c;

    int i, j;

    X = gsl_matrix_alloc(obs, degree);
    y = gsl_vector_alloc(obs);
    c = gsl_vector_alloc(degree);
    cov = gsl_matrix_alloc(degree, degree);

    for(i = 0; i < obs; i++)
    {
        for(j = 0; j < degree; j++)
        {
            gsl_matrix_set(X, i, j, pow(dx[i], j));
        }
        gsl_vector_set(y, i, dy[i]);
    }

    ws = gsl_multifit_linear_alloc(obs, degree);
    gsl_multifit_linear(X, y, c, cov, chisq, ws);

    /* store result ... */
    for(i = 0; i < degree; i++)
    {
        store[i] = gsl_vector_get(c, i);
    }

    gsl_multifit_linear_free(ws);
    gsl_matrix_free(X);
    gsl_matrix_free(cov);
    gsl_vector_free(y);
    gsl_vector_free(c);
    return true; /* we do not "analyse" the result (cov matrix mainly)
              to know if the fit is "good" */
}
