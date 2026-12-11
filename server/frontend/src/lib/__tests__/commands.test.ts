import { describe, expect, it } from "vitest";
import { ApiError } from "../api";
import { errorText } from "../commands";

describe("errorText", () => {
  it("translates known server codes", () => {
    expect(errorText("pl", new ApiError(409, { error: "token_rejected" }))).toBe("Sterownik odrzucił token API");
    expect(errorText("en", new ApiError(409, { error: "token_rejected" }))).toBe("The controller rejected the API token");
  });

  it("falls back to a generic message with the raw code", () => {
    expect(errorText("en", new ApiError(500, { error: "something_new" }))).toContain("something_new");
  });

  it("reports network errors", () => {
    expect(errorText("pl", new ApiError(0, {}))).toBe(errorText("pl", new Error("x")));
  });
});
