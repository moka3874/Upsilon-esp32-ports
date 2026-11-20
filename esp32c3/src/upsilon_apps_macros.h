// Macros AppsContainer generees pour le build ESP32-C3 (12 apps, ordre EPSILON_APPS).
// Reproduit les -D du Makefile : APPS_CONTAINER_* + includes des app.h.
// NOTE : avec HOME_DISPLAY_EXTERNALS=1, External::App n'est PAS compile
// (les apps externes passent par Home) -> 12 apps, pas 13.
#pragma once
#include "apps/calculation/app.h"
#include "apps/graph/app.h"
#include "apps/rpn/app.h"
#include "apps/code/app.h"
#include "apps/statistics/app.h"
#include "apps/probability/app.h"
#include "apps/solver/app.h"
#include "apps/atomic/app.h"
#include "apps/sequence/app.h"
#include "apps/regression/app.h"
#include "apps/reader/app.h"
#include "apps/settings/app.h"
#include "apps/tiktok/app.h"

#define APPS_CONTAINER_APPS_DECLARATION \
  Calculation::App m_CalculationApp; \
  Graph::App m_GraphApp; \
  Rpn::App m_RpnApp; \
  Code::App m_CodeApp; \
  Statistics::App m_StatisticsApp; \
  Probability::App m_ProbabilityApp; \
  Solver::App m_SolverApp; \
  Atomic::App m_AtomicApp; \
  Sequence::App m_SequenceApp; \
  Regression::App m_RegressionApp; \
  Reader::App m_ReaderApp; \
  Settings::App m_SettingsApp; \
  TikTok::App m_TikTokApp;

#define APPS_CONTAINER_SNAPSHOT_DECLARATIONS \
  Calculation::App::Snapshot m_snapshotCalculationAppSnapshot; \
  Graph::App::Snapshot m_snapshotGraphAppSnapshot; \
  Rpn::App::Snapshot m_snapshotRpnAppSnapshot; \
  Code::App::Snapshot m_snapshotCodeAppSnapshot; \
  Statistics::App::Snapshot m_snapshotStatisticsAppSnapshot; \
  Probability::App::Snapshot m_snapshotProbabilityAppSnapshot; \
  Solver::App::Snapshot m_snapshotSolverAppSnapshot; \
  Atomic::App::Snapshot m_snapshotAtomicAppSnapshot; \
  Sequence::App::Snapshot m_snapshotSequenceAppSnapshot; \
  Regression::App::Snapshot m_snapshotRegressionAppSnapshot; \
  Reader::App::Snapshot m_snapshotReaderAppSnapshot; \
  Settings::App::Snapshot m_snapshotSettingsAppSnapshot; \
  TikTok::App::Snapshot m_snapshotTikTokAppSnapshot;

#define APPS_CONTAINER_SNAPSHOT_CONSTRUCTORS \
  ,m_snapshotCalculationAppSnapshot() \
  ,m_snapshotGraphAppSnapshot() \
  ,m_snapshotRpnAppSnapshot() \
  ,m_snapshotCodeAppSnapshot() \
  ,m_snapshotStatisticsAppSnapshot() \
  ,m_snapshotProbabilityAppSnapshot() \
  ,m_snapshotSolverAppSnapshot() \
  ,m_snapshotAtomicAppSnapshot() \
  ,m_snapshotSequenceAppSnapshot() \
  ,m_snapshotRegressionAppSnapshot() \
  ,m_snapshotReaderAppSnapshot() \
  ,m_snapshotSettingsAppSnapshot() \
  ,m_snapshotTikTokAppSnapshot()

#define APPS_CONTAINER_SNAPSHOT_LIST \
  ,&m_snapshotCalculationAppSnapshot \
  ,&m_snapshotGraphAppSnapshot \
  ,&m_snapshotRpnAppSnapshot \
  ,&m_snapshotCodeAppSnapshot \
  ,&m_snapshotStatisticsAppSnapshot \
  ,&m_snapshotProbabilityAppSnapshot \
  ,&m_snapshotSolverAppSnapshot \
  ,&m_snapshotAtomicAppSnapshot \
  ,&m_snapshotSequenceAppSnapshot \
  ,&m_snapshotRegressionAppSnapshot \
  ,&m_snapshotReaderAppSnapshot \
  ,&m_snapshotSettingsAppSnapshot \
  ,&m_snapshotTikTokAppSnapshot

#define APPS_CONTAINER_SNAPSHOT_COUNT 13
#define EPSILON_APPS_NAMES "calculation", "graph", "rpn", "code", "statistics", "probability", "solver", "atomic", "sequence", "regression", "reader", "settings", "tiktok",
