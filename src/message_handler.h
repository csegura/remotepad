#pragma once

#include "client_channel.h"
#include "remote_pad.h"
#include <string_view>

// Executes one JSON message from a tablet and replies through the channel.
void handleClientMessage(ClientChannel& channel, std::string_view message, RemotePad& pad);
