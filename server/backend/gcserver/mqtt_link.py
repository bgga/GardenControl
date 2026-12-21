"""MQTT connection of the server (aiomqtt): subscribes to the controllers' topics under each base topic and
publishes commands (QoS1, never retained). Clean session: nothing is queued for later delivery."""
from __future__ import annotations

import asyncio
import logging
from typing import Awaitable, Callable

import aiomqtt

from .protocol import SUBSCRIPTIONS
from .settings import Settings

log = logging.getLogger("gcserver.mqtt")

OnMessage = Callable[[str, bytes, bool], Awaitable[None]]


class NotSent(Exception):
    """The message certainly never left the server (any other publish error leaves that open)."""


class MqttLink:
    def __init__(self, settings: Settings, client_id: str, on_message: OnMessage,
                 on_state: Callable[[bool], None] | None = None):
        self.s = settings
        self.client_id = client_id
        self.on_message = on_message
        self.on_state = on_state
        self.client: aiomqtt.Client | None = None
        self.connected = False
        self.last_error = ""
        self.connects = 0
        self._stop = asyncio.Event()

    def stop(self) -> None:
        self._stop.set()

    async def run(self) -> None:
        backoff = 1.0
        while not self._stop.is_set():
            try:
                async with aiomqtt.Client(
                    self.s.mqtt_host, self.s.mqtt_port,
                    username=self.s.mqtt_username or None, password=self.s.mqtt_password or None,
                    identifier=self.client_id, clean_session=True, keepalive=30, timeout=10,
                ) as client:
                    self.client = client
                    for base in self.s.base_topics:
                        for sub in SUBSCRIPTIONS:
                            await client.subscribe(f"{base}/+/{sub}", qos=1)
                    self.connected = True
                    self.connects += 1
                    self.last_error = ""
                    backoff = 1.0
                    log.info("connected to %s:%s", self.s.mqtt_host, self.s.mqtt_port)
                    if self.on_state:
                        self.on_state(True)
                    async for msg in client.messages:
                        payload = msg.payload if isinstance(msg.payload, bytes) else str(msg.payload or "").encode()
                        try:
                            await self.on_message(str(msg.topic), payload, bool(msg.retain))
                        except Exception:  # a bad message must never kill the link
                            log.exception("message handler failed for %s", msg.topic)
            except aiomqtt.MqttError as e:
                self.last_error = str(e)[:200]
                log.warning("MQTT: %s (retry in %.0f s)", self.last_error, backoff)
            finally:
                was = self.connected
                self.connected = False
                self.client = None
                if was and self.on_state:
                    self.on_state(False)
            try:
                await asyncio.wait_for(self._stop.wait(), timeout=backoff)
            except asyncio.TimeoutError:
                pass
            backoff = min(backoff * 2, 30.0)

    async def publish_command(self, topic: str, payload: bytes) -> None:
        """QoS1, retain=False. NotSent when nothing was sent; aiomqtt.MqttError when the broker did not confirm the
        message (the controller may still have received it)."""
        c = self.client
        if not self.connected or c is None:
            raise NotSent("mqtt_not_connected")
        try:
            await c.publish(topic, payload, qos=1, retain=False, timeout=5)
        except aiomqtt.MqttCodeError as e:  # refused by the client library before sending
            raise NotSent(str(e)) from e
