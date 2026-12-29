/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QtGlobal>

#include <chrono>

namespace OCC
{

/**
 * @brief What an upload is doing right now, beyond the number of bytes sent.
 *
 * Uploads in one request only use the Preparing stage; a file sent in pieces goes through the others too.
 */
struct UploadProgress {
    enum class Stage : quint8 {
        /// No details known; the byte count tells the progress.
        Transferring,
        /// The local file is read to compute its checksum.
        Preparing,
        /// Pieces of the file are sent to the server.
        SendingPieces,
        /// All pieces are on the server, which joins them into the final file.
        ServerJoining,
        /// A proxy stopped waiting for the join; the server is asked at intervals whether the file is there.
        CheckingServer,
    };

    /// How often the server is asked for the finished file before the upload fails.
    static constexpr int maxServerChecks = 20;
    static constexpr std::chrono::seconds serverCheckInterval{15};

    Stage stage = Stage::Transferring;
    /// HTTP status the proxy answered with, set in the CheckingServer stage.
    quint16 proxyStatusCode = 0;
    /// Number of the piece being sent, starting at 1. Equals pieceCount once all are sent.
    int currentPiece = 0;
    /// Number of pieces. An estimate while sending, because the piece size adapts to the connection.
    int pieceCount = 0;
    /// Number of the current check, starting at 1.
    int serverCheck = 0;
    /// Start of the wait for the server in milliseconds since the epoch, or 0 before it.
    qint64 waitingSinceMsecs = 0;
};

}
