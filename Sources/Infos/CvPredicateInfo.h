#pragma once
#ifndef CV_PREDICATE_INFO_H
#define CV_PREDICATE_INFO_H

#include "CvInfo.h"   // JSON-info base (mapFrom); on /I -> bare include

///<summary>
/// A defined predicate (json.md §3.5): a condition written once in Assets/Data/predicates/ and used by name.
/// The condition parser expands the name into the condition wherever it is used, so this info holds no
/// condition of its own; it registers the PREDICATE_ id, which is what lets the load census resolve a name.
///</summary>
class CvPredicateInfo : public CvInfo
{
};

#endif // CV_PREDICATE_INFO_H
