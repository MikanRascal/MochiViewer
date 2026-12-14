// #703 Tests for the new interface's dialog rules (indra/newview/ssnewuidialogrules.h): Enter is the default and never a
// destructive answer, Esc the safe answer (a fallback when no button is named Cancel / Close / No), the layout order of
// a dialog (primary last) and of a notification (primary first).
#include "ssnewuidialogrules.h"

#include <cstdio>
#include <string>
#include <vector>

namespace
{
int gFailures = 0;
void expect(bool ok, const std::string& what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what.c_str());
        ++gFailures;
    }
}
using ssdialog::Button;
// A notification's buttons as the confirm card reads them (destructive by ssdialog::destructive).
std::vector<Button> form(const std::string& notification, std::vector<Button> b)
{
    for (Button& x : b)
        x.destructive = ssdialog::destructive(notification, x);
    return b;
}
// okcancelbuttons: yestext default (index 0), notext (index 1)
std::vector<Button> okCancel(const std::string& notification, const std::string& yes, const std::string& no = "Cancel")
{
    return form(notification, { { "OK_okcancelbuttons", yes, true }, { "Cancel_okcancelbuttons", no } });
}
bool same(const std::vector<int>& a, const std::vector<int>& b) { return a == b; }
} // namespace

int main()
{
    using namespace ssdialog;

    // ---- destructive answers ----
    expect(destructiveLabel("Delete") && destructiveLabel("Delete folder") && destructiveLabel("Remove item(s) and delete"),
           "destructive: Delete, Delete folder, Remove ...");
    expect(destructiveLabel("Reset") && destructiveLabel("Put back") && destructiveLabel("Discard") && destructiveLabel("Undo") &&
               destructiveLabel("Clear parcel weather"),
           "destructive: Reset, Put back, Discard, Undo, Clear ...");
    expect(!destructiveLabel("OK") && !destructiveLabel("Save") && !destructiveLabel("Replace") && !destructiveLabel("Cancel") &&
               !destructiveLabel("Resetting") && !destructiveLabel("Keep editing") && !destructiveLabel("Removed"),
           "not destructive: OK, Save, Replace, Cancel, a longer word");
    expect(destructive("DeleteItems", { "Yes", "OK", true }) && !destructive("DeleteItems", { "No", "Cancel" }),
           "DeleteItems: its OK (the default) destroys, its Cancel does not");
    expect(!destructive("GenericAlertYesCancel", { "OK_okcancelbuttons", "Yes", true }), "a generic Yes is not destructive");

    // ---- Enter never fires a destructive answer; Esc is the safe one ----
    {
        // the prompts the audit lists: Pose Studio delete, Photo Studio delete, Reset layout, Put back, DeleteItems
        for (const auto& q : { std::pair<std::string, std::string>{ "SLPoseStudioConfirmDelete", "Delete" },
                               { "SLPhotoStudioConfirmFxDelete", "Delete" },
                               { "NewUIResetLayout", "Reset" },
                               { "FirstRunConfirmUndo", "Put back" } })
        {
            const Plan p = plan(okCancel(q.first, q.second), true);
            expect(p.action == 0 && p.enter == -1, q.first + ": Enter does nothing (the action destroys)");
            expect(p.esc == 1, q.first + ": Esc = Cancel");
            expect(same(p.order, { 1, 0 }), q.first + ": Cancel, then the action last");
        }
        const Plan d = plan(form("DeleteItems", { { "Yes", "OK", true }, { "No", "Cancel" } }), true);
        expect(d.enter == -1 && d.esc == 1 && same(d.order, { 1, 0 }), "DeleteItems: no Enter, Esc = No (Cancel), OK last");
        const Plan pd = plan(form("ProfileDiscardChanges", { { "Discard", "Discard", true }, { "Cancel", "Keep editing" } }), true);
        expect(pd.enter == -1 && pd.esc == 1 && same(pd.order, { 1, 0 }), "Profile's Discard: never Enter; Esc = Keep editing; Discard last");
        // a destructive answer that is not the default changes nothing for Enter, and is never Esc
        const Plan pu = plan(form("ProfileUnsavedChanges", { { "Save", "Save", true }, { "Discard", "Discard" }, { "Cancel", "Cancel" } }), true);
        expect(pu.enter == 0 && pu.esc == 2 && same(pu.order, { 1, 2, 0 }), "Save / Discard / Cancel: Enter Save, Esc Cancel; Discard, Cancel, Save");
    }
    {
        // an ordinary question keeps its default on Enter
        const Plan p = plan(okCancel("SLPoseStudioConfirmOverwrite", "Replace"), true);
        expect(p.enter == 0 && p.esc == 1 && same(p.order, { 1, 0 }), "Replace: Enter Replace, Esc Cancel, Replace last");
        const Plan ok = plan(form("GenericAlert", { { "OK_okbutton", "OK" } }), true);
        expect(ok.enter == 0 && ok.esc == 0 && same(ok.order, { 0 }), "one OK: Enter and Esc both");
        const Plan none = plan({}, true);
        expect(none.enter == -1 && none.esc == -1 && none.order.empty(), "no buttons: nothing");
    }

    // ---- Esc's fallback: no button named Cancel / Close / No ----
    {
        const Plan a = plan(form("X", { { "Accept", "Accept", true }, { "Decline", "Decline" } }), true);
        expect(a.esc == 1 && a.enter == 0, "Accept / Decline: Esc = Decline (the other safe answer)");
        const Plan y = plan(form("X", { { "Yes", "Yes" }, { "No", "No" } }), true);
        expect(y.esc == 1 && y.enter == 0 && same(y.order, { 1, 0 }), "Yes / No, none marked: Enter the first; Esc No; Yes last");
        const Plan c = plan(form("X", { { "close", "Close" } }), true);
        expect(c.esc == 0, "the implicit Close: Esc");
        const Plan od = plan(form("X", { { "OK", "OK", true }, { "Del", "Delete" } }), true);
        expect(od.esc == 0 && od.enter == 0 && same(od.order, { 1, 0 }), "OK / Delete: Esc falls back to OK (never Delete)");
        const Plan dd = plan(form("X", { { "a", "Delete" }, { "b", "Reset" } }), true);
        expect(dd.esc == -1 && dd.enter == -1, "every answer destroys: no Esc, no Enter");
        const Plan named = plan(form("X", { { "Go", "Go", true }, { "Later", "Later" }, { "cancel_x", "Stop" } }), true);
        expect(named.esc == 2 && same(named.order, { 1, 2, 0 }), "a name starting cancel: Esc; the alternatives, Cancel, then the action");
    }

    // ---- a dialog's own card: it names its primary and cancel ----
    {
        std::vector<Button> save = { { "", "Cancel", false, true }, { "", "Save", true } };
        const Plan s = plan(save, false);
        expect(s.enter == 1 && s.esc == 0 && same(s.order, { 0, 1 }), "Save outfit: Cancel, Save (filled, Enter)");
        std::vector<Button> keys = { { "", "Set empty" }, { "", "Default" }, { "", "Cancel", false, true } };
        const Plan k = plan(keys, false);
        expect(k.enter == -1 && k.esc == 2 && same(k.order, { 0, 1, 2 }), "Set key binding: no primary, Esc Cancel, form order");
        std::vector<Button> del = { { "", "Delete", true, false, true }, { "", "Keep" } };
        const Plan dl = plan(del, false);
        expect(dl.enter == -1 && dl.esc == 1 && same(dl.order, { 1, 0 }), "a card's destructive primary: no Enter, Esc the other, it last");
    }

    // ---- the certificate step: the risky Trust destroys, the safe choice is the default and Esc ----
    {
        std::vector<Button> cert = { { "OK_okcancelbuttons", "Trust", false, false, true }, { "Cancel_okcancelbuttons", "Cancel", true, true } };
        const Plan c = plan(cert, false);
        expect(c.enter == 1 && c.esc == 1 && same(c.order, { 0, 1 }), "certificate: Enter == Esc == the safe choice, last");
    }

    // ---- layout: a dialog's primary last, a notification's first ----
    expect(same(layout(Kind::Dialog, 3, 0), { 1, 2, 0 }), "dialog: primary last, the rest in order");
    expect(same(layout(Kind::Dialog, 2, 1), { 0, 1 }), "dialog: already last");
    expect(same(layout(Kind::Dialog, 2, -1), { 0, 1 }), "dialog: no primary, form order");
    expect(same(layout(Kind::Notification, 3, 2), { 2, 0, 1 }), "notification: primary first, the rest in order");
    expect(same(layout(Kind::Notification, 2, 0), { 0, 1 }), "notification: already first");
    expect(same(layout(Kind::Notification, 0, 0), {}), "nothing to lay out");

    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("PASS: dialog rules\n");
    return 0;
}
