// Included in retroFITS.cpp only for the optional reFramework build.
int PrepareForFramework(void*, const RF_Request* request, RF_Choice* choice) {
    if (!request || request->size < sizeof(RF_Request) || !request->source || !choice) return RF_ERROR;
    if (!request->ioStore) return RF_PASS;
    auto pending = std::make_unique<PendingOutfit>();
    int action;
    if (request->origin == RF_PLUGIN_ARCHIVE) {
        const int size = static_cast<int>(wcslen(request->source)) + 1;
        const NativePakPath filename{request->source, size, size};
        action = PreparePluginArchive<mesh_compatibility::Target::Rebirth105>(&filename, *pending);
    } else {
        action = PrepareLooseArchive(*request, *pending);
    }
    if (action == RF_REPLACE) choice->replacement = pending->replacement.c_str();
    choice->ticket = pending.release();
    return action;
}

void FinishFrameworkMount(void*, const RF_Request*, void* ticket, int outcome, const wchar_t*) {
    std::unique_ptr<PendingOutfit> pending(static_cast<PendingOutfit*>(ticket));
    if (!pending) return;
    if (!pending->trace.source.empty()) {
        pending->trace.Record(outcome != RF_MOUNTED ? "mount=blocked or rejected" :
            pending->replacement.empty() ? "mount=original accepted" : "mount=prepared accepted");
    }
    if (outcome == RF_MOUNTED && pending->accepted) pending->accepted();
}

bool ConnectFramework() {
    const auto host = RF_GetArchives(RF_ARCHIVES_V1);
    static const RF_Handler handler{sizeof(RF_Handler), "retroFITS", 0, 1, nullptr,
                                    PrepareForFramework, FinishFrameworkMount, nullptr};
    return host && host->size >= sizeof(RF_Archives) && host->offer(&rf::archives::engine)
        && host->add(&handler) && RF_InstallArchiveRoutes();
}
