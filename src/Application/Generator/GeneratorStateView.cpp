#include "Application/Generator/GeneratorStateView.h"

#include "Application/Generator/GeneratorPresenter.h"
#include "TheStars/Core/GenerationSettingsValidator.h"
#include "TheStars/Core/RenderSettingsValidator.h"

namespace TheStars
{
GeneratorViewState GeneratorStateView::Project(const GeneratorPresenter& presenter) const
{
    GeneratorViewState view;
    view.CatalogState = presenter.CatalogState_;
    view.Generation = presenter.Generation_;
    view.Export = presenter.Export_;

    view.ActiveCatalog = presenter.ActiveCatalog_;
    view.ActiveCatalogPath = presenter.ActiveCatalogPath_;
    if (presenter.ActiveCatalog_ != nullptr)
    {
        view.ActiveDisplayName = presenter.ActiveCatalog_->Metadata().DisplayName;
        view.ActiveStarCount = presenter.ActiveCatalog_->Size();
        view.ActiveHeroCount = presenter.ActiveCatalog_->Metadata().HeroCount;
    }

    view.CatalogBrowseFolder = presenter.CatalogBrowseFolder_;
    view.CatalogEntries = presenter.CatalogEntries_;
    view.Render = presenter.Render_;
    view.Rotation = presenter.Rotation_;
    view.Recipe = presenter.Recipe_;
    view.Settings = presenter.Settings_;
    view.Camera = presenter.Camera_;

    view.ReadOnly = presenter.EffectiveReadOnly();
    view.ProtectionUnlocked = presenter.ProtectionUnlocked_;
    view.IsDirty = presenter.IsDirty_ || presenter.RotationDirty_;
    view.GenerationPending = (presenter.Generation_ == GenerationState::Pending);
    view.RecipeValid = GenerationSettingsValidator::Validate(presenter.Recipe_).IsValid();
    view.RenderSettingsValid = RenderSettingsValidator::Validate(presenter.Render_).IsValid();
    view.CanGenerate = !view.ReadOnly && view.RecipeValid;
    view.CanCancel = (presenter.ActiveGenerationJobId_ != 0);

    const bool exportOptionsValid = view.Settings.Export.FaceSize == 256U || view.Settings.Export.FaceSize == 512U
        || view.Settings.Export.FaceSize == 1024U || view.Settings.Export.FaceSize == 2048U
        || view.Settings.Export.FaceSize == 4096U;
    view.CanExport = view.ActiveCatalog != nullptr && view.RenderSettingsValid && exportOptionsValid
        && view.Settings.Export.Format == 0 && !view.Settings.Export.OutputFolder.empty()
        && view.Export != ExportJobState::Running;

    view.GenerationRequestId = presenter.GenerationRequestId_;
    view.GenerationProgress = presenter.GenerationProgress_;
    view.LastGenerationElapsedMs = presenter.LastGenerationElapsedMs_;
    view.LastGenerationElapsedValid = presenter.LastGenerationElapsedValid_;
    view.ExportProgressCurrent = presenter.ExportProgressCurrent_;
    view.ExportProgressTotal = presenter.ExportProgressTotal_;
    view.ExportProgressFace = presenter.ExportProgressFace_;

    view.UiVisible = presenter.UiVisible_;
    view.StatusStringId = presenter.StatusStringId_;
    view.Notifications = presenter.Notifications_;
    view.LastError = presenter.LastError_;
    return view;
}
} // namespace TheStars
