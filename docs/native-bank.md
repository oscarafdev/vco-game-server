# Original bank panel

The bank NPC opens the original client's bank window instead of a temporary
dialogue with fixed deposit and withdrawal amounts. Choose the bank account
option, enter amounts in the original withdrawal/deposit fields and confirm.

The server closes the NPC dialogue, refreshes the character's `Money` and
`BankMoney` properties, then sends the original `BankMoneyInfo` command.
The original window emits `EncashMoney <amount>` and `DepositMoney <amount>`
when confirmed. The existing balance limits, available-funds checks and
configured bank NPC/range checks apply to these commands. Opening the window
does not transfer money. Legacy deposit/withdrawal dialogue options also open
the native window instead of transferring a fixed amount.

Bank logic lives in `src/game/bank.cpp`, with its interface in
`include/vco/game/bank.hpp`. The dialogue and inventory command router reuse
that module. The existing money-transfer subsystem is separate; this change
does not introduce transfer fees, interest, credit, account types or new rules.

## Original-client evidence

The supported beta includes `resource/UI/main/dlg/DlgBank.xml`. Its original
controls are `lblhaveMoney`, `lblsaveMoney`, `inputencashmoney`,
`inputsavemoney` and `btnOK`.

Original `UILogic_Main.dll` SHA-256:
`99E4AF656FE0822890C33F285CD7BFBF48ED1B81F475AB9FA2FEF3ED8146A2B5`.

- `0x10018b60` handles `BankMoneyInfo`, refreshes the view and shows it.
- The same handler hides the bank on `CloseMenu`.
- `0x10018ca0` reads the current entity's `BankMoney` and `Money` properties.
- The original confirmation path uses `EncashMoney %d` at `0x1001918a` and
  `DepositMoney %d` at `0x100191de`.

Addresses refer to the original image at its preferred base. No client binary
or UI resource change is required for this server integration.

## Validation

The automated original-resource suite covers panel-opening order, both current
balances, selected amounts through actual beta command packets, rejection of
stale interactions and complete character-state persistence through a SQLite
close/reopen. Existing NPC authorization and silver-cap tests remain in place.

Validated with the original client: opening the NPC account option, entering
a withdrawal of 12 and a deposit of 37, and confirming through the native
window changed cash/bank balances from 1900/100 to 1875/125. A fresh client
process displayed the same 1875/125 balances. A subsequent native withdrawal
of 25 restored the test character's original 1900/100 balances. Other account
records and the character's remaining progress were preserved. This validation
covers the deposit/withdrawal tab; it does not establish the transfer tab.

On the BBO profile, the isolated QA server accepted a deposit of 37 and a
withdrawal of 12, rejected requests above the available balances, and saved
75 silver in cash and 25 in the bank. The full character record matched after
reconnect. The original BBO window displayed those same balances after another
login. BBO transaction commands were exercised through the protocol fixture.

The BBO client itself subsequently confirmed a deposit of 30, a withdrawal of
10 and a transfer of 25 from its original bank tabs. On reconnect, the sender
had 110 silver in cash and 45 in the bank, and the recipient had 25 silver in
cash. Both complete saved character records matched before and after reconnect.
The sender's original bank window displayed the same preserved balances.
