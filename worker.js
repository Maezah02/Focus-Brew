
export default {
  async fetch(request, env) {

    // Allow requests from ESP32 and browser
    const corsHeaders = {
      "Access-Control-Allow-Origin": "*",
      "Access-Control-Allow-Methods": "POST, OPTIONS",
      "Access-Control-Allow-Headers": "Content-Type"
    };

    if (request.method === "OPTIONS") {
      return new Response(null, {
        headers: corsHeaders
      });
    }

    if (request.method !== "POST") {
      return Response.json(
        { error: "Please use POST" },
        { status: 405, headers: corsHeaders }
      );
    }

    try {

      // STEP 1: Receive information from ESP32
      const data = await request.json();

      const weather = data.weather;
      const temperature = data.temperature;
      const breakDuration = Number(data.break_duration);

      const previousActivities = Array.isArray(data.previous_activities)
        ? data.previous_activities
            .filter(item => typeof item === "string")
            .slice(0, 4)
        : [];

      // STEP 2: Validate incoming information
      const validDurations = [5, 15, 20, 25, 30];

      if (
        typeof weather !== "string" ||
        weather.trim().length === 0 ||
        typeof temperature !== "number" ||
        !Number.isFinite(temperature) ||
        !validDurations.includes(breakDuration)
      ) {
        return Response.json(
          { error: "Invalid input data" },
          { status: 400, headers: corsHeaders }
        );
      }

      // STEP 3: Create the AI prompt
      const previousList = previousActivities.length > 0
        ? previousActivities.join(", ")
        : "None";

      const prompt = `
        You are a study break assistant.

        Weather: ${weather}
        Temperature: ${temperature} degrees Celsius
        Available break time: ${breakDuration} minutes

        Previously suggested activities:
        ${previousList}

        Recommend ONE realistic activity for a student.

        Rules:
        - Maximum 18 characters, including spaces.
        - Use a short activity name, not a full sentence.
        - Do not include an explanation.
        - Do not include a duration.
        - Use plain English letters and spaces.
        - The activity must fit within the available time.
        - Consider weather and temperature.
        - Avoid unsafe outdoor activities.
        - Do not repeat previous activities.
        - Suggest a genuinely different activity.

        Examples:
        Stretch indoors
        Make tea
        Short walk
        Rest your eyes
        Deep breathing
        Read a book

        Return a JSON object containing only
        the activity field.
      `;

      // STEP 4: Send request to Gemini
      const aiResponse = await fetch(
        "https://generativelanguage.googleapis.com/v1beta/models/gemini-3.5-flash-lite:generateContent",
        {
          method: "POST",

          headers: {
            "Content-Type": "application/json",
            "x-goog-api-key": env.GEMINI_API_KEY
          },

          body: JSON.stringify({

            contents: [
              {
                parts: [
                  { text: prompt }
                ]
              }
            ],

            generationConfig: {
              responseMimeType: "application/json",

              responseSchema: {
                type: "OBJECT",
                properties: {
                  activity: { type: "STRING" }
                },
                required: ["activity"]
              },

              temperature: 0.7,
              maxOutputTokens: 200
            }
          })
        }
      );

      // STEP 5: Read Gemini response
      const aiData = await aiResponse.json();

      if (!aiResponse.ok) {
        console.error("Gemini API error:", aiData);

        return Response.json(
          { error: "Gemini request failed" },
          { status: 502, headers: corsHeaders }
        );
      }

      // STEP 6: Extract generated JSON
      const generatedText =
        aiData.candidates?.[0]?.content?.parts?.[0]?.text;

      if (!generatedText) {
        throw new Error("Gemini returned an empty response");
      }

      const recommendation = JSON.parse(generatedText);

      // STEP 7: Validate activity
      if (typeof recommendation.activity !== "string") {
        throw new Error("Invalid activity format");
      }

      const activity = recommendation.activity.trim();

      if (
        activity.length === 0 ||
        activity.length > 18 ||
        !/^[A-Za-z ]+$/.test(activity)
      ) {
        throw new Error("Invalid activity name");
      }

      // Check for repeated activities
      const repeated = previousActivities.some(
        previous =>
          previous.trim().toLowerCase() ===
          activity.toLowerCase()
      );

      if (repeated) {
        return Response.json(
          { error: "Repeated activity. Please try again." },
          { status: 502, headers: corsHeaders }
        );
      }

      // STEP 8: Return only the activity to ESP32
      return Response.json(
        { activity: activity },
        { headers: corsHeaders }
      );

    } catch (error) {

      console.error("Worker error:", error);

      return Response.json(
        { error: "Something went wrong" },
        { status: 500, headers: corsHeaders }
      );
    }
  }
};
