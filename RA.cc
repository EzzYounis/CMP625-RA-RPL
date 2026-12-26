/*
 * Copyright (c) 2010, Swedish Institute of Computer Science.
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the Institute nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE INSTITUTE AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE INSTITUTE OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 * This file is part of the Contiki operating system.
 *
 */
#include "Policy.h"
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#define CLOCK_SECOND 1000UL
#define RPL_INFINITE_RANK 65535
#define LINK_STATS_ETX_DIVISOR 128
#define RPL_WITH_MC 0
#define MIN(x,y) ((x)<(y)?(x):(y))
#define MAX(x,y) ((x)>(y)?(x):(y))
#define LOG_INFO(...) ((void)0)
namespace {
struct Model final : Policy {
typedef uint16_t rpl_rank_t;
typedef uint32_t clock_time_t;
struct link_stats { uint16_t etx; clock_time_t last_tx_time; };
typedef struct {struct link_stats stats; clock_time_t better_parent_since; uint16_t rank;} rpl_nbr_t;
struct {struct {rpl_nbr_t *preferred_parent;} dag; uint16_t min_hoprankinc;} curr_instance{};
clock_time_t now=0;
clock_time_t clock_time(void){return now;}
const struct link_stats *rpl_neighbor_get_link_stats(rpl_nbr_t *n){return &n->stats;}
#ifdef RPL_MRHOF_CONF_SQUARED_ETX
#define RPL_MRHOF_SQUARED_ETX RPL_MRHOF_CONF_SQUARED_ETX
#else /* RPL_MRHOF_CONF_SQUARED_ETX */
#define RPL_MRHOF_SQUARED_ETX 0
#endif /* RPL_MRHOF_CONF_SQUARED_ETX */

/* Configuration parameters of RFC6719. Reject parents that have a higher
 * link metric than the following. The default value is 512. */
#ifdef RPL_MRHOF_CONF_MAX_LINK_METRIC
#define MAX_LINK_METRIC     RPL_MRHOF_CONF_MAX_LINK_METRIC
#else /* RPL_MRHOF_CONF_MAX_LINK_METRIC */
#define MAX_LINK_METRIC     512 /* Eq ETX of 4 */
#endif /* RPL_MRHOF_CONF_MAX_LINK_METRIC */

/* Reject parents that have a higher path cost than the following. */
#ifdef RPL_MRHOF_CONF_MAX_PATH_COST
#define MAX_PATH_COST      RPL_MRHOF_CONF_MAX_PATH_COST
#else /*  RPL_MRHOF_CONF_MAX_PATH_COST */
#define MAX_PATH_COST      32768   /* Eq path ETX of 256 */
#endif /* RPL_MRHOF_CONF_MAX_PATH_COST */

#if !RPL_MRHOF_SQUARED_ETX
/* Hysteresis of MRHOF: the rank must differ more than PARENT_SWITCH_THRESHOLD_DIV
 * in order to switch preferred parent. Default in RFC6719: 192, eq ETX of 1.5. */
#define RANK_THRESHOLD 192 /* Eq ETX of 1.5 */
#else /* !RPL_MRHOF_SQUARED_ETX */
#define RANK_THRESHOLD 384 /* Eq ETX of sqrt(3) */
#endif /* !RPL_MRHOF_SQUARED_ETX */

/* Additional, custom hysteresis based on time. If a neighbor was consistently
 * better than our preferred parent for at least TIME_THRESHOLD, switch to
 * this neighbor regardless of RANK_THRESHOLD. */
#define TIME_THRESHOLD (10 * 60 * CLOCK_SECOND)

/*---------------------------------------------------------------------------*/

/* CMP625: experimental ETX degradation-history extension.
 * Disabled by default so existing firmware remains unchanged. */
#if defined(CMP625_CONF_RPL_HISTORY) && CMP625_CONF_RPL_HISTORY
#define CMP625_ETX_DEGRADE_DELTA (LINK_STATS_ETX_DIVISOR / 2)
#define CMP625_ETX_SEVERE_DELTA  LINK_STATS_ETX_DIVISOR
#define CMP625_MODERATE_HOLD    (15 * CLOCK_SECOND)
#define CMP625_SEVERE_HOLD      (5 * CLOCK_SECOND)

struct {
  rpl_nbr_t *parent;
  uint16_t reference_etx;
  clock_time_t degradation_since;
  uint8_t degraded;
} cmp625_link_history{};
#endif

#if defined(CMP625_CONF_RPL_V2) && CMP625_CONF_RPL_V2

#if defined(CMP625_CONF_RPL_HISTORY) && CMP625_CONF_RPL_HISTORY
#error "Select either CMP625 V1 or V2"
#endif
#if RPL_MRHOF_SQUARED_ETX
#error "V2 pilot requires linear ETX"
#endif
struct {
  rpl_nbr_t *parent;
  clock_time_t sample, since;
  uint16_t reference, last_etx;
  uint8_t degraded;
} cmp625_v2{};

void
cmp625_v2_reset(void)
{
  cmp625_v2.parent = NULL;
  cmp625_v2.degraded = 0;
}

#endif
void
reset(void)
{
#if defined(CMP625_CONF_RPL_V2) && CMP625_CONF_RPL_V2
  cmp625_v2_reset();
#endif
#if defined(CMP625_CONF_RPL_HISTORY) && CMP625_CONF_RPL_HISTORY
  cmp625_link_history.parent = NULL;
  cmp625_link_history.degraded = 0;
#endif
  LOG_INFO("reset MRHOF\\n");
}
/*---------------------------------------------------------------------------*/
uint16_t
nbr_link_metric(rpl_nbr_t *nbr)
{
  const struct link_stats *stats = rpl_neighbor_get_link_stats(nbr);
  return stats != NULL ? stats->etx : 0xffff;
}
/*---------------------------------------------------------------------------*/
uint16_t
link_metric_to_rank(uint16_t etx)
{
#if RPL_MRHOF_SQUARED_ETX
  uint32_t squared_etx = ((uint32_t)etx * etx) / LINK_STATS_ETX_DIVISOR;
  return (uint16_t)MIN(squared_etx, 0xffff);
#else /* RPL_MRHOF_SQUARED_ETX */
  return etx;
#endif /* RPL_MRHOF_SQUARED_ETX */
}
/*---------------------------------------------------------------------------*/
uint16_t
nbr_path_cost(rpl_nbr_t *nbr)
{
  uint16_t base;

  if(nbr == NULL) {
    return 0xffff;
  }

#if RPL_WITH_MC
  /* Handle the different MC types */
  switch(curr_instance.mc.type) {
    case RPL_DAG_MC_ETX:
      base = nbr->mc.obj.etx;
      break;
    case RPL_DAG_MC_ENERGY:
      base = nbr->mc.obj.energy.energy_est << 8;
      break;
    default:
      base = nbr->rank;
      break;
  }
#else /* RPL_WITH_MC */
  base = nbr->rank;
#endif /* RPL_WITH_MC */

  /* path cost upper bound: 0xffff */
  return MIN((uint32_t)base + link_metric_to_rank(nbr_link_metric(nbr)), 0xffff);
}
/*---------------------------------------------------------------------------*/
rpl_rank_t
rank_via_nbr(rpl_nbr_t *nbr)
{
  uint16_t min_hoprankinc;
  uint16_t path_cost;

  if(nbr == NULL) {
    return RPL_INFINITE_RANK;
  }

  min_hoprankinc = curr_instance.min_hoprankinc;
  path_cost = nbr_path_cost(nbr);

  /* Rank lower-bound: nbr rank + min_hoprankinc */
  return MAX(MIN((uint32_t)nbr->rank + min_hoprankinc, RPL_INFINITE_RANK), path_cost);
}
/*---------------------------------------------------------------------------*/
int
nbr_has_usable_link(rpl_nbr_t *nbr)
{
  uint16_t link_metric = nbr_link_metric(nbr);
  /* Exclude links with too high link metrics  */
  return link_metric <= MAX_LINK_METRIC;
}
/*---------------------------------------------------------------------------*/
int
nbr_is_acceptable_parent(rpl_nbr_t *nbr)
{
  uint16_t path_cost = nbr_path_cost(nbr);
  /* Exclude links with too high link metrics or path cost (RFC6719, 3.2.2) */
  return nbr_has_usable_link(nbr) && path_cost <= MAX_PATH_COST;
}
/*---------------------------------------------------------------------------*/
int
within_hysteresis(rpl_nbr_t *nbr)
{
  uint16_t path_cost = nbr_path_cost(nbr);
  uint16_t parent_path_cost = nbr_path_cost(curr_instance.dag.preferred_parent);

  int within_rank_hysteresis = path_cost + RANK_THRESHOLD > parent_path_cost;
  int within_time_hysteresis = nbr->better_parent_since == 0
    || (clock_time() - nbr->better_parent_since) <= TIME_THRESHOLD;

  /* As we want to consider neighbors that are either beyond the rank or time
  hystereses, return 1 here iff the neighbor is within both hystereses. */
  return within_rank_hysteresis && within_time_hysteresis;
}
/*---------------------------------------------------------------------------*/

#if defined(CMP625_CONF_RPL_HISTORY) && CMP625_CONF_RPL_HISTORY
/* Observe the preferred link before making parent-selection decisions. */
void
cmp625_observe_parent_etx(rpl_nbr_t *parent)
{
  uint16_t etx;
  uint16_t reference;

  if(parent == NULL) {
    return;
  }

  etx = nbr_link_metric(parent);

  if(etx == 0 || etx > MAX_LINK_METRIC) {
    cmp625_link_history.degraded = 0;
    return;
  }

  if(cmp625_link_history.parent != parent ||
     cmp625_link_history.reference_etx == 0) {
    cmp625_link_history.parent = parent;
    cmp625_link_history.reference_etx = etx;
    cmp625_link_history.degraded = 0;
    return;
  }

  reference = cmp625_link_history.reference_etx;

  if(etx < reference) {
    cmp625_link_history.reference_etx = etx;
    cmp625_link_history.degraded = 0;
  } else if((uint16_t)(etx - reference) >=
            CMP625_ETX_DEGRADE_DELTA) {
    if(!cmp625_link_history.degraded) {
      cmp625_link_history.degradation_since = clock_time();
      cmp625_link_history.degraded = 1;
      LOG_INFO("CMP625 HISTORY degradation detected: ETX %u reference %u rise %u\n",
               etx, reference, (uint16_t)(etx - reference));
    }
  } else {
    cmp625_link_history.degraded = 0;
    /* Slowly adapt the reference to normal ETX fluctuations. */
    cmp625_link_history.reference_etx =
      (uint16_t)(((uint32_t)3 * reference + etx) / 4);
  }
}

/* Hold only a still-usable preferred parent during short degradation. */
int
cmp625_hold_temporary_degradation(rpl_nbr_t *parent)
{
  uint16_t etx;
  uint16_t rise;
  clock_time_t hold_duration;

  if(parent == NULL || !nbr_is_acceptable_parent(parent) ||
     !cmp625_link_history.degraded ||
     cmp625_link_history.parent != parent) {
    return 0;
  }

  etx = nbr_link_metric(parent);
  rise = etx - cmp625_link_history.reference_etx;

  hold_duration = rise >= CMP625_ETX_SEVERE_DELTA
    ? CMP625_SEVERE_HOLD : CMP625_MODERATE_HOLD;

  {
    clock_time_t elapsed = clock_time() -
      cmp625_link_history.degradation_since;
    int hold = elapsed < hold_duration;

    LOG_INFO("CMP625 HISTORY hold check: ETX %u reference %u rise %u elapsed %lu hold %lu decision %s\n",
             etx, cmp625_link_history.reference_etx, rise,
             (unsigned long)elapsed, (unsigned long)hold_duration,
             hold ? "HOLD" : "ALLOW");
    return hold;
  }
}
#endif

#if defined(CMP625_CONF_RPL_V2) && CMP625_CONF_RPL_V2

/* Treat repeated candidate comparisons of one sample as one observation. */
void
cmp625_v2_observe(rpl_nbr_t *p)
{
  const struct link_stats *s;
  uint16_t e;
  if(p == NULL || !nbr_is_acceptable_parent(p)) {
    cmp625_v2_reset();
    return;
  }
  s = rpl_neighbor_get_link_stats(p);
  if(s == NULL || s->etx == 0) {
    cmp625_v2_reset();
    return;
  }
  e = s->etx;
  if(cmp625_v2.parent != p) {
    cmp625_v2.parent = p;
    cmp625_v2.reference = e;
    cmp625_v2.degraded = 0;
  } else if(cmp625_v2.sample == s->last_tx_time && cmp625_v2.last_etx == e) {
    return;
  } else if((uint32_t)e >= (uint32_t)cmp625_v2.reference + LINK_STATS_ETX_DIVISOR / 2) {
    if(!cmp625_v2.degraded) {
      cmp625_v2.since = clock_time();
      cmp625_v2.degraded = 1;
    }
  } else {
    cmp625_v2.degraded = 0;
    cmp625_v2.reference = e < cmp625_v2.reference ? e :
      (uint16_t)((3UL * cmp625_v2.reference + e) / 4);
  }
  cmp625_v2.sample = s->last_tx_time;
  cmp625_v2.last_etx = e;
}

/* Use stock time hysteresis. Change only the path-cost margin.
 * Initial 1.5x, linear decay to 0.5x at twice the severity horizon.
 * Time runs from first detected degradation, with no timer-driven switch.
 */
int
cmp625_v2_within(rpl_nbr_t *candidate)
{
  rpl_nbr_t *p = curr_instance.dag.preferred_parent;
  clock_time_t age, horizon;
  uint32_t threshold;
  int stock, keep;
  stock = within_hysteresis(candidate);
  if(!cmp625_v2.degraded || p == NULL || p != cmp625_v2.parent) {
    return stock;
  }
  age = (clock_time_t)(clock_time() - cmp625_v2.since);
  horizon = (cmp625_v2.last_etx - cmp625_v2.reference >= LINK_STATS_ETX_DIVISOR
             ? 5UL : 15UL) * CLOCK_SECOND;
  threshold = RANK_THRESHOLD / 2;
  if(age < 2UL * horizon) {
    threshold += RANK_THRESHOLD -
      (uint32_t)(((uint64_t)RANK_THRESHOLD * age) / (2UL * horizon));
  }
  keep = (uint32_t)nbr_path_cost(candidate) + threshold > nbr_path_cost(p)
    && (candidate->better_parent_since == 0 ||
        (clock_time_t)(clock_time() - candidate->better_parent_since) <= TIME_THRESHOLD);
  if(stock != keep) {
    LOG_INFO("CMP625 V2 decision ETX=%u ref=%u age_ticks=%lu margin=%lu stock_keep=%d v2_keep=%d\n",
             (unsigned)cmp625_v2.last_etx, (unsigned)cmp625_v2.reference,
             (unsigned long)age, (unsigned long)threshold, stock, keep);
  }
  return keep;
}

#endif
rpl_nbr_t *
best_parent(rpl_nbr_t *nbr1, rpl_nbr_t *nbr2)
{
  int nbr1_is_acceptable;
  int nbr2_is_acceptable;
#if defined(CMP625_CONF_RPL_V2) && CMP625_CONF_RPL_V2
  cmp625_v2_observe(curr_instance.dag.preferred_parent);
#endif

#if defined(CMP625_CONF_RPL_HISTORY) && CMP625_CONF_RPL_HISTORY
  cmp625_observe_parent_etx(curr_instance.dag.preferred_parent);
#endif

  nbr1_is_acceptable = nbr1 != NULL && nbr_is_acceptable_parent(nbr1);
  nbr2_is_acceptable = nbr2 != NULL && nbr_is_acceptable_parent(nbr2);

#if defined(CMP625_CONF_RPL_HISTORY) && CMP625_CONF_RPL_HISTORY
  if(curr_instance.dag.preferred_parent != NULL) {
    rpl_nbr_t *parent = curr_instance.dag.preferred_parent;
    uint16_t etx = nbr_link_metric(parent);

    if(cmp625_link_history.degraded || etx > MAX_LINK_METRIC) {
      LOG_INFO("CMP625 HISTORY selection: ETX=%u degraded=%u acceptable1=%d acceptable2=%d parent1=%d parent2=%d hysteresis1=%d hysteresis2=%d\n",
               etx,
               cmp625_link_history.degraded,
               nbr1_is_acceptable,
               nbr2_is_acceptable,
               nbr1 == parent,
               nbr2 == parent,
               nbr1_is_acceptable ? within_hysteresis(nbr1) : -1,
               nbr2_is_acceptable ? within_hysteresis(nbr2) : -1);
    }
  }
#endif


  if(!nbr1_is_acceptable) {
    return nbr2_is_acceptable ? nbr2 : NULL;
  }
  if(!nbr2_is_acceptable) {
    return nbr1_is_acceptable ? nbr1 : NULL;
  }

  /* Maintain stability of the preferred parent. Switch only if the gain
  is greater than RANK_THRESHOLD, or if the neighbor has been better than the
  current parent for at more than TIME_THRESHOLD. */
  if(nbr1 == curr_instance.dag.preferred_parent &&
#if defined(CMP625_CONF_RPL_V2) && CMP625_CONF_RPL_V2
     (cmp625_v2_within(nbr2)
#else
     (within_hysteresis(nbr2)
#endif
#if defined(CMP625_CONF_RPL_HISTORY) && CMP625_CONF_RPL_HISTORY
      || cmp625_hold_temporary_degradation(nbr1)
#endif
     )) {
    return nbr1;
  }
  if(nbr2 == curr_instance.dag.preferred_parent &&
#if defined(CMP625_CONF_RPL_V2) && CMP625_CONF_RPL_V2
     (cmp625_v2_within(nbr1)
#else
     (within_hysteresis(nbr1)
#endif
#if defined(CMP625_CONF_RPL_HISTORY) && CMP625_CONF_RPL_HISTORY
      || cmp625_hold_temporary_degradation(nbr2)
#endif
     )) {
    return nbr2;
  }

  return nbr_path_cost(nbr1) < nbr_path_cost(nbr2) ? nbr1 : nbr2;
}
/*---------------------------------------------------------------------------*/

 // CMP625 reliability extension. Input observations never include future loss masks.
 int hits[10]{};
 bool ready=false, low=false, changed=false, extra=false;
 unsigned since=0,lastChange=0;
 void observe(const int *h,int tick) override {
   ready=tick>=10;
   for(int i=0;i<10;i++)hits[i]=h[i];
 }
 bool accelerated() const override {return extra;}
 rpl_nbr_t neighbors[10]{};
 Model(){curr_instance.min_hoprankinc=128;reset();}
 int choose(unsigned ms,const int *cost,const int *rank) override {
   now=ms;
   auto old=curr_instance.dag.preferred_parent;
   for(int k=0;k<10;k++){
     auto &n=neighbors[k];
     if(n.stats.etx!=cost[k])n.stats.last_tx_time=ms;
     n.stats.etx=cost[k];n.rank=rank[k];
   }
   rpl_nbr_t *alt=nullptr;
   for(auto &n:neighbors){
     if(&n==old)continue;
     if(old && nbr_is_acceptable_parent(&n) && nbr_path_cost(&n)<nbr_path_cost(old)){
       if(!n.better_parent_since)n.better_parent_since=ms;
     } else n.better_parent_since=0;
     if(nbr_is_acceptable_parent(&n) && (!alt||nbr_path_cost(&n)<nbr_path_cost(alt)))alt=&n;
   }
   auto p=best_parent(old,alt);
   extra=false;
   if(old && nbr_is_acceptable_parent(old)){
     int i=int(old-neighbors);
     if(!ready || hits[i]>=9)low=false;
     else if(!low){low=true;since=ms;}
     // Cooldown limits only extra RA switches. Stock and forced failover always have priority.
     if(p==old && low && ms-since>=5000 && (!changed || ms-lastChange>=15000)){
       for(int j=0;j<10;j++){
         auto cand=&neighbors[j];
         if(!nbr_is_acceptable_parent(cand) || 10*(hits[j]-hits[i])<15)continue;
         if(nbr_path_cost(cand)+16>nbr_path_cost(old))continue;
         if(p==old || nbr_path_cost(cand)<nbr_path_cost(p))p=cand;
       }
       extra=p!=old;
     }
   }
   if(p!=old){
     low=false;
     if(old){lastChange=ms;changed=true;}
   }
   if(p!=old){reset();for(auto &n:neighbors)n.better_parent_since=0;}
   curr_instance.dag.preferred_parent=p;
   if(p!=old && p)(void)best_parent(p,nullptr);
   return p?int(p-neighbors):-1;
 }
};
}
Policy *makeRA(){return new Model();}
