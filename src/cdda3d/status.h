// cdda3d: tells the client about the two long silences: loading and saving.
#pragma once
#ifndef CATA_SRC_CDDA3D_STATUS_H
#define CATA_SRC_CDDA3D_STATUS_H

#include <string>

namespace cdda3d
{

// Called from loading_ui. CDDA reports a label only, no amount of work done.
void on_loading( const std::string &context, const std::string &step );
void on_loading_done();

// Lives as long as game::save() runs. The client must not kill the engine in
// that time. Call succeeded() if everything was written.
class saving_scope
{
    public:
        saving_scope();
        ~saving_scope();
        saving_scope( const saving_scope & ) = delete;
        saving_scope &operator=( const saving_scope & ) = delete;
        void succeeded();

    private:
        bool ok_ = false;
};

} // namespace cdda3d

#endif // CATA_SRC_CDDA3D_STATUS_H
