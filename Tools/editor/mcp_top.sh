#!/bin/bash
# mcp_top.sh <top-level tool> [arguments json]: list_toolsets / describe_toolset of the editor MCP
URL=http://127.0.0.1:8000/mcp
H=(-H "Content-Type: application/json" -H "Accept: application/json, text/event-stream")
HDR=/d/HimalayanTruckSim_UE/scratch/mcp_top_hdr_$$.txt
curl -s -D $HDR -o /dev/null --max-time 20 "${H[@]}" -X POST $URL -d '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"mcp_top","version":"1"}}}'
SID=$(grep -i "^mcp-session-id" $HDR | tr -d '\r' | cut -d' ' -f2); rm -f $HDR
curl -s -o /dev/null "${H[@]}" -H "Mcp-Session-Id: $SID" -X POST $URL -d '{"jsonrpc":"2.0","method":"notifications/initialized"}'
curl -s --max-time 60 "${H[@]}" -H "Mcp-Session-Id: $SID" -X POST $URL -d "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"$1\",\"arguments\":${2:-{\}}}}"
