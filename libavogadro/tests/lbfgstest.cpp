#include "config.h"
#include <QtTest>

#include "xtb/lbfgs.h"

#include <cmath>
#include <limits>
#include <vector>

using Avogadro::Xtb::LBfgs;

class LbfgsTest : public QObject
{
  Q_OBJECT
private slots:
  void quadraticConverges();
  void rosenbrockConverges();
  void maxEvaluationsStops();
  void historyResetWorks();
  // Design D1 (retry-storm fix): a failed trial ends the shrink search at the
  // first failure (no further shrunk trials re-paying the SCF cost), the
  // single small-step fallback runs once, and a NaN result is never accepted
  // into the optimizer's energy/gradient state.
  void failedTrialStopsLineSearch();
};

// f = sum((x-3)^2), grad = 2(x-3). Two "atoms" -> four coordinates.
void LbfgsTest::quadraticConverges()
{
  std::vector<double> coords = { 0.0, 0.0, 0.0, 0.0 };
  auto evaluate = [](const std::vector<double>& c, std::vector<double>& g) -> double {
    double f = 0.0;
    for (size_t i = 0; i < c.size(); ++i) {
      double d = c[i] - 3.0;
      f += d * d;
      g[i] = 2.0 * d;
    }
    return f;
  };
  auto shouldStop = [](int evals) -> bool { return evals >= 100; };

  LBfgs lbfgs;
  LBfgs::Result r = lbfgs.minimize(coords, evaluate, shouldStop);
  QVERIFY(r.finalGradNorm < 1e-6);
  QVERIFY(r.evaluations <= 100);
}

// Rosenbrock a=1 b=100 from (-1.2, 1.0).
void LbfgsTest::rosenbrockConverges()
{
  std::vector<double> coords = { -1.2, 1.0 };
  auto evaluate = [](const std::vector<double>& c, std::vector<double>& g) -> double {
    const double a = 1.0;
    const double b = 100.0;
    double x = c[0];
    double y = c[1];
    double f = (a - x) * (a - x) + b * (y - x * x) * (y - x * x);
    g[0] = -2.0 * (a - x) - 4.0 * b * x * (y - x * x);
    g[1] = 2.0 * b * (y - x * x);
    return f;
  };
  auto shouldStop = [](int evals) -> bool { return evals >= 1000; };

  LBfgs lbfgs;
  LBfgs::Result r = lbfgs.minimize(coords, evaluate, shouldStop);
  QVERIFY(std::fabs(coords[0] - 1.0) < 1e-2);
  QVERIFY(std::fabs(coords[1] - 1.0) < 1e-2);
  QVERIFY(r.evaluations <= 1000);
}

// Same Rosenbrock but the caller stops after 10 evaluations.
void LbfgsTest::maxEvaluationsStops()
{
  std::vector<double> coords = { -1.2, 1.0 };
  auto evaluate = [](const std::vector<double>& c, std::vector<double>& g) -> double {
    const double a = 1.0;
    const double b = 100.0;
    double x = c[0];
    double y = c[1];
    double f = (a - x) * (a - x) + b * (y - x * x) * (y - x * x);
    g[0] = -2.0 * (a - x) - 4.0 * b * x * (y - x * x);
    g[1] = 2.0 * b * (y - x * x);
    return f;
  };
  auto shouldStop = [](int evals) -> bool { return evals >= 10; };

  LBfgs lbfgs;
  LBfgs::Result r = lbfgs.minimize(coords, evaluate, shouldStop);
  QVERIFY(r.evaluations <= 11);
}

// Run to partial convergence, reset history, run again: still converges.
void LbfgsTest::historyResetWorks()
{
  std::vector<double> coords = { -1.2, 1.0 };
  auto evaluate = [](const std::vector<double>& c, std::vector<double>& g) -> double {
    const double a = 1.0;
    const double b = 100.0;
    double x = c[0];
    double y = c[1];
    double f = (a - x) * (a - x) + b * (y - x * x) * (y - x * x);
    g[0] = -2.0 * (a - x) - 4.0 * b * x * (y - x * x);
    g[1] = 2.0 * b * (y - x * x);
    return f;
  };
  auto shouldStop = [](int evals) -> bool { return evals >= 20; };

  LBfgs lbfgs;
  LBfgs::Result r1 = lbfgs.minimize(coords, evaluate, shouldStop);
  QVERIFY(r1.evaluations <= 21);

  lbfgs.resetHistory();
  auto shouldStop2 = [](int evals) -> bool { return evals >= 1000; };
  LBfgs::Result r2 = lbfgs.minimize(coords, evaluate, shouldStop2);
  QVERIFY(std::fabs(coords[0] - 1.0) < 1e-2);
  QVERIFY(std::fabs(coords[1] - 1.0) < 1e-2);
  QVERIFY(r2.evaluations <= 1000);
}

// Design D1 (retry-storm fix): a failed evaluation (non-finite energy) stops
// the shrink search at the first failure. The step performs exactly two
// evaluations — the failed trial and the single small-step fallback — and
// never accepts a NaN result: a finite fallback is accepted, a failed fallback
// leaves the previously accepted point untouched and reports step-failed.
void LbfgsTest::failedTrialStopsLineSearch()
{
  // f = (x-3)^2 + (y-3)^2. Accepted point at (0,0): f=18, grad=(-6,-6).
  std::vector<double> coords = { 0.0, 0.0 };
  double energy = 18.0;
  std::vector<double> grad = { -6.0, -6.0 };
  int evals = 0;
  auto shouldStop = [](int e) -> bool { return e >= 1000; };

  // Scenario A: the first trial fails (NaN); the fallback succeeds (finite).
  {
    LBfgs lbfgs;
    double gnorm = lbfgs.gradNorm(grad);
    int evalCount = 0;
    auto evaluate = [&](const std::vector<double>& c,
                        std::vector<double>& g) -> double {
      ++evalCount;
      if (evalCount == 1) {
        // First trial: failed evaluation (NaN energy and gradient).
        g[0] = std::numeric_limits<double>::quiet_NaN();
        g[1] = std::numeric_limits<double>::quiet_NaN();
        return std::numeric_limits<double>::quiet_NaN();
      }
      // Fallback: finite result for the small step.
      double d0 = c[0] - 3.0;
      double d1 = c[1] - 3.0;
      g[0] = 2.0 * d0;
      g[1] = 2.0 * d1;
      return d0 * d0 + d1 * d1;
    };

    bool cont = lbfgs.step(coords, energy, grad, evals, gnorm, evaluate, shouldStop);
    // Exactly two evaluations: the failed trial + the fallback. The shrink
    // search stopped at the first failure instead of running up to kMaxShrink.
    QCOMPARE(evalCount, 2);
    // The step accepted the finite fallback (not NaN), so it reports continue.
    QVERIFY(cont);
    QVERIFY(std::isfinite(energy));
    QVERIFY(std::isfinite(grad[0]) && std::isfinite(grad[1]));
  }

  // Scenario B: the first trial fails (NaN) AND the fallback also fails (NaN).
  {
    std::vector<double> coordsB = { 0.0, 0.0 };
    double energyB = 18.0;
    std::vector<double> gradB = { -6.0, -6.0 };
    int evalsB = 0;
    LBfgs lbfgs;
    double gnormB = lbfgs.gradNorm(gradB);
    int evalCountB = 0;
    auto evaluateB = [&](const std::vector<double>& c,
                         std::vector<double>& g) -> double {
      ++evalCountB;
      g[0] = std::numeric_limits<double>::quiet_NaN();
      g[1] = std::numeric_limits<double>::quiet_NaN();
      return std::numeric_limits<double>::quiet_NaN();
    };

    bool cont = lbfgs.step(coordsB, energyB, gradB, evalsB, gnormB, evaluateB,
                           shouldStop);
    // Two evaluations (failed trial + failed fallback), then step-failed.
    QCOMPARE(evalCountB, 2);
    QVERIFY(!cont);
    // The accepted point is untouched (no NaN accepted into the state).
    QCOMPARE(coordsB[0], 0.0);
    QCOMPARE(coordsB[1], 0.0);
    QCOMPARE(energyB, 18.0);
    QCOMPARE(gradB[0], -6.0);
    QCOMPARE(gradB[1], -6.0);
  }
}

QTEST_MAIN(LbfgsTest)
#include "lbfgstest.moc"
