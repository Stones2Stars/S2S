#pragma once
#ifndef CV_STATUS_CONSUMER_H
#define CV_STATUS_CONSUMER_H

//
//	CvStatusConsumer -- the spine consumer that ticks every status store (docs/specs/state.md).
//
//	A status is reduced on the fact for a step of its player's turn, never by a call placed inside a turn's
//	processing: a city's statuses on SEVT_CITIES_TURN_STARTED, a unit's on SEVT_UNITS_TURN_STARTED, the player's on
//	the city step its PlayerStatus names (Engine/CvStatus.h) -- once a turn, during the player's own step.
//

///<summary>Registers the status consumer on the event spine, once (from spineRegisterConsumers).</summary>
void statusRegisterConsumer();

#endif // CV_STATUS_CONSUMER_H
