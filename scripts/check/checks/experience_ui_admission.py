"""Execute experience UI write controllers from their production source bodies."""
from pathlib import Path
from checks._admission_fixture import body, header, execute

NAME = "experience-ui-admission"
STAGE = "source"
DESCRIPTION = "experience UI retains original writes/callbacks on refusal and never replays accepted writes"
GUARDS = "Refused save lost, permission action replaced, Apply disabled on refusal, crossing retarget, or accepted failure replay."


def fixture(root):
    root = Path(root)
    profile = (root / "indra/newview/llfloaterexperienceprofile.cpp").read_text()
    region = (root / "indra/newview/llfloaterregioninfo.cpp").read_text()
    declarations = header(root / "indra/newview/llfloaterexperienceprofile.h")
    declarations += "\n" + body((root / "indra/newview/llfloaterregioninfo.h").read_text(),
                               "class LLPanelRegionExperiences :") + ";\n"
    declarations = declarations.replace("protected:", "public:").replace("private:", "public:")
    methods = [body(profile, marker) for marker in (
        "void experienceWriteNotice(",
        "void LLFloaterExperienceProfile::onClickPermission(",
        "void LLFloaterExperienceProfile::onClickForget(",
        "void LLFloaterExperienceProfile::submitPermission(",
        "void LLFloaterExperienceProfile::requestExperienceDetails(",
        "void LLFloaterExperienceProfile::experienceCallback(",
        "void LLFloaterExperienceProfile::setSaveControlsEnabled(",
        "void LLFloaterExperienceProfile::doSave(",
        "void LLFloaterExperienceProfile::onSaveComplete(",
        "bool LLFloaterExperienceProfile::canClose(",
        "bool LLFloaterExperienceProfile::handleSaveChangesDialog(",
        "bool LLFloaterExperienceProfile::hasPermission(",
        "void LLFloaterExperienceProfile::experiencePermissionResults(",
        "void LLFloaterExperienceProfile::permissionWriteResult(",
        "void LLFloaterExperienceProfile::experienceUpdateResult(")]
    methods += ["struct LLExperienceHandler {\n" + body(profile,
        "void experienceCallback(const LLSD& experienceDetails)") + "\n};"]
    methods += [body(region, marker) for marker in (
        "void LLPanelRegionInfo::onBtnSet(",
        "LLSD LLPanelRegionExperiences::addIds(",
        "bool LLPanelRegionExperiences::sendUpdate(",
        "void LLPanelRegionExperiences::experienceUpdateCallback(",
        "void LLPanelRegionExperiences::processResponse(")]
    editor = (root / "indra/newview/llpanelexperiencelisteditor.cpp").read_text()
    methods += [body(editor, marker) for marker in (
        "void LLPanelExperienceListEditor::onItems(",
        "void LLPanelExperienceListEditor::experienceDetailsCallback(",
        "void LLPanelExperienceListEditor::onExperienceDetails(")]
    # Refresh rendering is a fixture boundary; guard wiring is separately checked.
    assert "if (mSavePending) return;" in body(profile, "void LLFloaterExperienceProfile::refreshExperience(")
    assert "if (mSavePending) return;" in body(profile, "void LLFloaterExperienceProfile::onFieldChanged(")
    assert "if (mExperienceUpdatePending) return false;" in body(region, "bool LLPanelRegionExperiences::refreshFromRegion(")
    template = (root / "scripts/check/experience_ui_admission_fixture.cpp.in").read_text()
    return template.replace("@ADMISSION@", header(root / "indra/llcommon/lladmission.h")).replace(
        "@CLASS@", declarations).replace("@METHODS@", "\n\n".join(methods))


def run(ctx, result):
    execute(ctx, result, fixture(ctx.root), "experience-ui")
    result.summary = "actual write/Apply bodies: all refusals/OOM, retained source, no accepted replay; typed reads preserve IDs, synchronous/weak callbacks"
