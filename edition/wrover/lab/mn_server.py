"""Specialize the staged Sendspin server for one outgoing MnCast PCM stream.
The normal Music Assistant receiver, S3 and the original vendor tree are independent.
Stop the build if upstream anchors change.
"""
from pathlib import Path


def configure(component: Path):
    def region(file, start, end, replacement):
        path = component / 'src' / file
        src = path.read_text(encoding="utf-8")
        if src.count(start) != 1:
            raise RuntimeError(f"Check MnCast server hook {file} {start!r}")
        i = src.index(start)
        j = src.index(end, i + len(start))
        path.write_text(src[:i] + replacement + src[j:], encoding="utf-8", newline="\n")

    def body(file, signature, code):
        region(file, signature, '\n}', signature + '\n    ' + code)

    # All MnCast group sessions dial out. Do not bind a listener or load
    # the HTTP upgrade server. Reject accidental inbound configurations.
    body('server_core.cpp', 'bool ServerCore::listen(uint16_t port) {', 'return false;')
    # The server only offers a player stream and its control/metadata roles.
    # No artwork, remote analysis channels or microphone upload from a peer.
    region('playback_policy.cpp', '        const bool implemented = ', '\n        if (implemented',
           '''        const bool implemented = (role == PLAYER_ROLE && hello.player_v1_support) ||
                                 role == CONTROLLER_ROLE || role == METADATA_ROLE;''')
    region('server.cpp', '    settings.session.hello = ServerHello{', '\n    settings.session.',
           '    settings.session.hello = ServerHello{config.name, config.languages, {}};')
    region('messages.cpp', '    if (is_listed(hello.supported_roles, "source@v1")',
           '    parse_pair_methods(', '')
    region('messages.cpp', '    if (!payload["artwork"].isNull()) {', '    return state;', '')
    region('group.cpp', '    set.analyses = this->analyses(overflow);',
           '    if (set != this->pipelines_)', '')
    region('group_audio.cpp', '    for (Analysis& analysis : this->analyses_) {\n        //',
           '    progressed = this->post_drain_started(view)', '')
    region('group_audio.cpp', '    this->follow_analyses(view);', '\n', '')
    region('artwork_worker.cpp', '    : deliver_(std::move(deliver)),',
           '\n\nArtworkWorker::~', '    : deliver_(std::move(deliver)) {}')
    body('artwork_worker.cpp', 'bool ArtworkWorker::post(ArtworkJob job) {', 'return false;')
    region('log.h', '#define SS_LOG_AT(', '\n#define SS_LOGE(',
           '#define SS_LOG_AT(logger, level, ...) do {} while (false)\n')
    region('server_core.cpp', '        this->dial_failed(target, "internal RAM is low");', '\n',
           '        printf("MnCast: insufficient internal RAM for group connection\\n");\n'
           '        this->dial_failed(target, "internal RAM is low");')
    flags = component / 'cmake/esp_idf.cmake'
    with flags.open('a', encoding='utf-8', newline='\n') as out:
        out.write('\ntarget_compile_options(${COMPONENT_LIB} PRIVATE -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable)\n')
