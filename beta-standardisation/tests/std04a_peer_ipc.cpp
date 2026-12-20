// SPDX-License-Identifier: MIT
#include <consensus/amount.h>
#include <node/peer_qualification_slots.h>
#include <cassert>

#ifndef IPC_SCHEMA_MAX_MONEY
#error Supply the schema maxMoney literal as IPC_SCHEMA_MAX_MONEY
#endif
static_assert(MAX_MONEY == IPC_SCHEMA_MAX_MONEY, "Schema and consensus limit differ");

int main()
{
    using node::QualificationInboundSlots;
    assert(!QualificationInboundSlots(false, false, 8, 2));
    assert(!QualificationInboundSlots(false, true, 8, 2));
    assert(!QualificationInboundSlots(true, true, 8, 2));
    assert(QualificationInboundSlots(true, false, 8, 2).value_or(-1) == 6);
    assert(QualificationInboundSlots(true, false, 8, 0).value_or(-1) == 8);
    assert(QualificationInboundSlots(true, false, 8, 8).value_or(-1) == 0);
    assert(QualificationInboundSlots(true, false, 8, 9).value_or(-1) == 0);
}
